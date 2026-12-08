#include "openosc/ui/scope/source.hpp"
#include "openosc/ui/scope/column_cache.hpp"
#include "openosc/ui/scope/math_scale.hpp"
#include "openosc/ui/scope/trigger_phase.hpp"
#include <algorithm>
#include <optional>

namespace openosc::plot {
namespace {
struct Bucket {
    int32_t first = 0, last = 0, low = 0, high = 0;
    int64_t sum = 0;
    uint32_t lowAt = 0, highAt = 0, count = 0;
    __attribute__((always_inline)) void push(int32_t value) {
        if (!count)
            first = low = high = value;
        accumulate(value, count);
        last = value;
        ++count;
    }
    __attribute__((always_inline)) void accumulate(int32_t value, uint32_t at) {
        if (value < low) {
            low = value;
            lowAt = at;
        }
        if (value > high) {
            high = value;
            highAt = at;
        }
        sum += value;
    }
    void close(int32_t value, uint32_t points) { last = value; count = points; }
    // An empty bucket given a whole column at once: the same fields push() would leave.
    void take(const scope::ColumnStats &c) {
        if (!c.count) return;
        first = c.first * 256; last = c.last * 256; low = c.low * 256; high = c.high * 256;
        sum = int64_t(c.sum) * 256; lowAt = c.lowAt; highAt = c.highAt; count = c.count;
    }
    // Adjacent ranges preserve the first occurrence of each extreme, like push().
    void append(const Bucket &tail) {
        if (!tail.count) return;
        if (!count) { *this = tail; return; }
        if (tail.low < low) { low = tail.low; lowAt = count + tail.lowAt; }
        if (tail.high > high) { high = tail.high; highAt = count + tail.highAt; }
        last = tail.last; sum += tail.sum; count += tail.count;
    }
};
// Reduction::Adaptive: each column's average, in pixels, between the column pass and adapt(), within
// one projectTime(). Scratch in DTCM .bss (the linker keeps the stack's 48 KiB beside it), not in
// Storage: the AXI SRAM that shares the capture arena has no room left.
#if OPENOSC_BOARD == 702
int16_t means[1][MaximumWidth];
#else
int16_t means[3][MaximumWidth];
#endif
} // namespace
bool Model::projectTime(const scope::FrameView &frame, bool fresh, uint32_t now, const ColumnCache *cache) {
    Source source(frame, options_, statistics_);
    constexpr unsigned math = MathView::TraceIndex;
    constexpr int DcLimit = 4096, AcLimit = 16384;
    const bool mathOn = OPENOSC_BOARD != 702 && source.enabled(math); // CH1 op CH2: two inputs.
    const bool removeDc = mathOn && options_.mathView.removeDc;
    if (mathOn) {
        const int divisions = PlotFrame::verticalDivisions(options_.usesSquareGrid());
        const auto &view = options_.mathView;
        const auto &input = frame.metadata().channels[0];
        double divisionQ8 = source.mathDivisionQ8(divisions) * 100 / view.gainPercent;
        if (input.calibrated) {
            const double voltsPerQ8 = input.voltsPerCode / 256;
            mathScaleStep_ = view.scaleStep ? view.scaleStep : MathScale::atLeast(divisionQ8 * voltsPerQ8);
            const double inputVolts = MathScale::volts(mathScaleStep_);
            mathPerDivision_ = inputVolts * input.probeNumerator / input.probeDenominator;
            divisionQ8 = inputVolts / voltsPerQ8;
        } else {
            mathScaleStep_ = 0;
            mathPerDivision_ = divisionQ8 / 256;
        }
        axes_[math].configureMath(divisionQ8, view.positionPermille, viewport_.height, divisions);
    }
    int64_t mathSum = 0;
    uint32_t mathPoints = 0;
    // Columns reduced ahead (ColumnCache, while the display waited) for this frame and window.
    const unsigned ready = cache ? cache->ready(frame.metadata(), viewport_) : 0;
    for (unsigned c = 0; c < TraceLanes; ++c) {
        auto &trace = storage_.lane(c);
        trace.enabled = source.enabled(c);
        trace.clippedTop = trace.clippedBottom = false;
        trace.adcClipped = false;
        trace.zero = axes_[c].origin;
    }
    const bool aggregate = viewport_.aggregates();
    const bool sharedColumns = sharesReadoutColumns();
    // Keep Screen measurements on the original time window and column boundaries.
    const auto &metadata = frame.metadata();
    Viewport measurement = viewport_;
    if (!sharedColumns) {
        if (!measurement.calculate(metadata, options_, readoutWidth_, viewport_.height)) return false;
        if (measurement.phased(metadata, options_)) {
            const auto phase = TriggerPhase::before(frame, options_);
            if (phase) measurement.calculate(metadata, options_, readoutWidth_, viewport_.height, phase);
        }
    }
    const bool splitColumns = !sharedColumns && measurement.aggregates();
    const bool pairedMath = source.enabled(math) && frame.pairs();
    const bool showFirst = source.enabled(0), showSecond = source.enabled(1);
    // A Roll record keeps its envelope: Adaptive decides from the whole screen's noise, so a change of
    // that decision would redraw all of the history in the other form.
    const bool adaptive = aggregate && options_.averaging <= 1 && options_.reduction == Reduction::Adaptive &&
                          !frame.metadata().hasRollPhase();
    int32_t excursion[2] = {};
    auto &screen = storage_.screen;
    screen.count[0] = screen.count[1] = 0;
    screen.valid[0] = screen.valid[1] = false;
    screen.first = UINT32_MAX; screen.last = 0;
    screen.minimum[0] = screen.minimum[1] = 127; screen.maximum[0] = screen.maximum[1] = -128;
    screen.sequence = frame.metadata().sequence; ++screen.projection;
    scope::BandEstimate bands[2];
    const auto collect = [&](unsigned x, unsigned cached, uint32_t first, uint32_t last, Bucket (&bucket)[3]) {
        // Plain traces reduce channel pairs together, one visit per word. With MATH, use its
        // sample reader so the combined trace and the two inputs see the same samples.
        if (options_.math == Math::Off) {
            if (showFirst && showSecond && frame.pairs()) {
                scope::ColumnStats columns[2];
                if (x < cached) { columns[0] = cache->columns(x)[0]; columns[1] = cache->columns(x)[1]; }
                else if (!ColumnCache::reduce(frame, first, last, columns)) return false;
                bucket[0].take(columns[0]); bucket[1].take(columns[1]);
                statistics_.sourceReads += 2 * (last - first);
            } else for (unsigned c = 0; c < 2; ++c) if (source.enabled(c)) {
                auto reader = frame.cursor(scope::Channel(c), first);
                scope::ColumnStats column;
                if (reader.column(last - first, column) != last - first) return false;
                bucket[c].take(column);
                statistics_.sourceReads += last - first;
            }
        } else if (pairedMath) {
            const uint32_t n = last - first;
            if (!n) return true;
            auto reader = frame.pairCursor(first);
            int16_t firstCode, secondCode;
            if (!reader.next(firstCode, secondCode)) return false;
            int32_t a = firstCode * 256, b = secondCode * 256, combined = source.combine(a, b);
            // The column starts with empty buckets. Record the first point before reducing the rest.
            if (showFirst) bucket[0].push(a);
            if (showSecond) bucket[1].push(b);
            bucket[math].push(combined);
            if (n > 1) {
                uint32_t at = 1;
                if (reader.run(n - 1, [&](int16_t left, int16_t right) __attribute__((always_inline)) {
                        a = left * 256; b = right * 256; combined = source.combine(a, b);
                        if (showFirst) bucket[0].accumulate(a, at);
                        if (showSecond) bucket[1].accumulate(b, at);
                        bucket[math].accumulate(combined, at);
                        ++at;
                    }) != n - 1) return false;
                if (showFirst) bucket[0].close(a, n);
                if (showSecond) bucket[1].close(b, n);
                bucket[math].close(combined, n);
            }
            statistics_.sourceReads += 2 * n;
        } else for (uint32_t i = first; i < last; ++i) {
            int32_t values[3];
            if (!source.sample(i, values)) return false;
            for (unsigned c = 0; c < 3; ++c)
                if (source.enabled(c)) bucket[c].push(values[c]);
        }
        return true;
    };
    const auto readout = [&](uint32_t first, uint32_t last, const Bucket (&bucket)[3]) {
        if (first >= last) return;
        screen.first = std::min(screen.first, first); screen.last = std::max(screen.last, last);
        for (unsigned c = 0; c < 2; ++c) if (bucket[c].count) {
            const auto &b = bucket[c];
            const auto n = screen.count[c]++;
            const auto low = int16_t(b.low / 256), high = int16_t(b.high / 256);
            screen.codes[c][n] = int8_t(b.first / 256);
            screen.spans[c][n] = uint8_t(high - low);
            screen.minimum[c] = std::min(screen.minimum[c], low);
            screen.maximum[c] = std::max(screen.maximum[c], high);
            bands[c].add(low, high);
        }
    };
    // With two grids, visit consecutive ranges cut at both sets of column boundaries. Roll can
    // give the windows different endpoints, so some samples belong to only one of the grids.
    unsigned readoutColumn = 0;
    uint32_t measureFirst = 0, measureLast = 0, measureAt = 0;
    Bucket measured[3];
    if (splitColumns) {
        measurement.column(0, metadata.samples, measureFirst, measureLast);
        measureAt = measureFirst;
    }
    const auto measureThrough = [&](uint32_t end, Bucket *drawn, uint32_t drawAt) {
        const auto addRange = [&](uint32_t first, uint32_t last, Bucket *into, Bucket *also = nullptr) {
            Bucket part[3];
            if (!collect(0, 0, first, last, part)) return false;
            for (unsigned c = 0; c < 3; ++c) {
                into[c].append(part[c]);
                if (also) also[c].append(part[c]);
            }
            return true;
        };
        while (readoutColumn < measurement.width && measureAt < end) {
            if (drawn && drawAt < measureAt && !addRange(drawAt, measureAt, drawn)) return false;
            const uint32_t stop = std::min(measureLast, end);
            if (measureAt < stop && !addRange(measureAt, stop, measured, drawn)) return false;
            measureAt = stop;
            drawAt = stop;
            if (measureAt == measureLast) {
                readout(measureFirst, measureLast, measured);
                for (auto &b : measured) b = {};
                if (++readoutColumn < measurement.width) {
                    measurement.column(readoutColumn, metadata.samples, measureFirst, measureLast);
                    measureAt = measureFirst;
                }
            }
        }
        return !drawn || drawAt >= end || addRange(drawAt, end, drawn);
    };
    // Compute each shared column boundary once.
    std::optional<Viewport::Columns> columns;
    if (aggregate) columns.emplace(viewport_, 0, metadata.samples);
    uint32_t boundary = columns ? columns->boundary() : 0;
    for (unsigned x = 0; x < viewport_.width; ++x) {
        Bucket bucket[3];
        if (aggregate) {
            const uint32_t first = boundary;
            columns->next();
            const uint32_t last = boundary = columns->boundary();
            if (splitColumns) {
                if ((measureAt < first && !measureThrough(first, nullptr, 0)) || !measureThrough(last, bucket, first)) return false;
            } else if (!collect(x, ready, first, last, bucket)) return false;
            if (sharedColumns) readout(first, last, bucket);
        } else {
            int32_t values[3];
            if (source.interpolate(viewport_.position(x), values))
                for (unsigned c = 0; c < 3; ++c)
                    if (source.enabled(c))
                        bucket[c].push(values[c]);
        }
        if (adaptive)
            for (unsigned c = 0; c < 2; ++c) if (source.enabled(c) && bucket[c].count) {
                const auto &b = bucket[c];
                excursion[c] = std::max(excursion[c], (b.high - b.low - std::abs(b.last - b.first)) / 256);
            }
        for (unsigned c = 0; c < TraceLanes; ++c) {
            auto &out = storage_.lane(c).columns[x];
            out = {};
            if (!source.enabled(c) || !bucket[c].count) {
                storage_.averageValid[c][x] = false;
                continue;
            }
            const auto &b = bucket[c];
            const auto &axis = axes_[c];
            const int limit = removeDc && c == math ? AcLimit : DcLimit;
            if (removeDc && c == math) {
                mathSum += b.sum;
                mathPoints += b.count;
            }
            if (options_.averaging > 1) {
                const int32_t value = b.sum / b.count;
                auto &average = storage_.averages[c][x];
                if (!storage_.averageValid[c][x])
                    average = value;
                else if (fresh)
                    average += (value - average) / options_.averaging;
                storage_.averageValid[c][x] = true;
                out.first = out.a = out.b = out.last = axis.pixel(average, limit);
            } else if (options_.reduction==Reduction::Mean) {
                out.first=out.a=out.b=out.last=axis.pixel(b.sum/b.count, limit);
            } else {
                if (adaptive) means[c][x] = axis.pixel(b.sum / b.count, limit);
                out = {axis.pixel(b.first, limit), axis.pixel(b.lowAt <= b.highAt ? b.low : b.high, limit),
                       axis.pixel(b.lowAt <= b.highAt ? b.high : b.low, limit), axis.pixel(b.last, limit)};
            }
            auto &trace = storage_.lane(c);
            if (c < 2)
                trace.adcClipped = trace.adcClipped || b.low <= -32768 || b.high >= 32512;
            trace.clippedTop = trace.clippedTop || std::min(out.a, out.b) < 0;
            trace.clippedBottom = trace.clippedBottom || std::max(out.a, out.b) >= viewport_.height;
            ++statistics_.columns;
        }
    }
    // Frame averaging draws each column's mean, averaged over frames, whatever Samples says.
    for (unsigned c = 0; c < TraceLanes; ++c)
        storage_.lane(c).mean = options_.averaging > 1 || options_.reduction == Reduction::Mean;
    if (adaptive) adapt(excursion, fresh, now);
    else for (auto &choice : adaptive_) choice.reset(); // Decided afresh when Adaptive applies again.
    if (TraceLanes > math && mathPoints) {
        // Remove the visible mean in the projected columns. The extended mapping above retains
        // headroom for an off-screen DC component until this shift is applied.
        const auto &axis = axes_[math];
        const int shift = axis.origin - axis.pixel(int32_t(mathSum / mathPoints), AcLimit);
        const auto move = [&](int16_t y) { return int16_t(std::clamp(y + shift, -DcLimit, DcLimit)); };
        auto &trace = storage_.lane(math);
        trace.clippedTop = trace.clippedBottom = false;
        for (unsigned x = 0; x < viewport_.width; ++x) {
            auto &c = trace.columns[x];
            if (c.first == Missing) continue;
            c = {move(c.first), move(c.a), move(c.b), move(c.last)};
            trace.clippedTop |= std::min(c.a, c.b) < 0;
            trace.clippedBottom |= std::max(c.a, c.b) >= viewport_.height;
        }
    }
    if (splitColumns && !measureThrough(metadata.samples, nullptr, 0)) return false;
    screenSeries(frame, measurement, source, bands);
    for (unsigned c = 0; c < 2; ++c)
        if (options_.peakHold && storage_.traces[c].enabled) {
            auto &peak = storage_.peaks[c];
            const auto &trace = storage_.traces[c];
            if (!peak.enabled)
                peak = trace;
            else
                for (unsigned x = 0; x < viewport_.width; ++x) {
                    const auto &p = trace.columns[x];
                    auto &b = peak.columns[x];
                    if (p.first == Missing)
                        continue;
                    if (b.first == Missing) {
                        b = p;
                        continue;
                    }
                    const auto low = std::min({b.a, b.b, p.a, p.b}), high = std::max({b.a, b.b, p.a, p.b});
                    b.a = low;
                    b.b = high;
                }
            peak.enabled = true;
        }
    xyCount_ = 0;
    return true;
}
void Model::adapt(const int32_t (&excursion)[2], bool fresh, uint32_t now) {
    const auto &screen = storage_.screen;
    bool mean[3] = {};
    for (unsigned c = 0; c < 2; ++c) {
        const unsigned n = screen.count[c];
        if (!storage_.traces[c].enabled || !n) {
            adaptive_[c].reset();
            continue;
        }
        uint8_t spans[MaximumWidth];
        std::copy(screen.spans[c], screen.spans[c] + n, spans);
        std::nth_element(spans, spans + n / 2, spans + n);
        const int noise = spans[n / 2], band = screen.maximum[c] - screen.minimum[c];
        // Columns holding the whole swing (a fast signal, or noise alone) or one with a narrow
        // excursion beyond its noise (a pulse an average would hide) keep their extremes; the
        // choice holds across records (AdaptiveChoice).
        mean[c] = adaptive_[c].update(noise, band, excursion[c], fresh, now);
    }
    mean[2] = mean[0] && mean[1]; // Math: averaged only where both of its channels are.
    for (unsigned c = 0; c < TraceLanes; ++c) {
        auto &trace = storage_.lane(c);
        trace.mean = mean[c];
        if (!mean[c] || !trace.enabled) continue;
        trace.clippedTop = trace.clippedBottom = false;
        for (unsigned x = 0; x < viewport_.width; ++x) {
            auto &out = trace.columns[x];
            if (out.first == Missing) continue;
            out.first = out.a = out.b = out.last = means[c][x];
            trace.clippedTop = trace.clippedTop || out.a < 0;
            trace.clippedBottom = trace.clippedBottom || out.a >= viewport_.height;
        }
    }
}
// Completes the screen series: an aggregated window keeps its per-column samples; a window of
// fewer points than columns takes each of its record points (at most MaximumWidth) as they are.
void Model::screenSeries(const scope::FrameView &frame, const Viewport &window, const Source &source, scope::BandEstimate (&bands)[2]) {
    auto &screen = storage_.screen;
    const auto &m = frame.metadata();
    const double rate = m.samplesPerSecond.value();
    screen.aggregated = window.aggregates();
    if (screen.aggregated) {
        screen.samplesPerSecond = rate * window.width * 65536.0 / double(window.spanQ16 + 65536);
    } else {
        const int64_t a = std::max<int64_t>(0, -Viewport::floorSample(-window.startQ16));
        const int64_t b = std::min<int64_t>(m.samples, Viewport::floorSample(window.startQ16 + int64_t(window.spanQ16)) + 1);
        screen.first = uint32_t(std::min<int64_t>(a, m.samples)); screen.last = uint32_t(std::max<int64_t>(a, b));
        screen.samplesPerSecond = rate;
        for (unsigned c = 0; c < 2; ++c) {
            if (!source.enabled(c)) continue;
            for (uint32_t i = screen.first; i < screen.last && screen.count[c] < MaximumWidth; ++i) {
                int16_t code;
                if (!frame.signedCode(scope::Channel(c), i, code)) break;
                screen.codes[c][screen.count[c]++] = int8_t(code);
                screen.minimum[c] = std::min(screen.minimum[c], code);
                screen.maximum[c] = std::max(screen.maximum[c], code);
                bands[c].add(code, code);
            }
        }
    }
    if (screen.first >= screen.last) screen.first = screen.last = 0;
    for (unsigned c = 0; c < 2; ++c) {
        screen.valid[c] = source.enabled(c) && screen.count[c] > 0;
        screen.band[c] = screen.valid[c] ? bands[c].band() : scope::SignalBand{};
    }
}
} // namespace openosc::plot
