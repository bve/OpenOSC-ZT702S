#pragma once
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/acquisition/readouts.hpp"
#include "openosc/ui/scope/channel_view.hpp"
#include <cstdio>

namespace openosc::ui {
class MeasurementEditor final : public PropertyList {
public:
    void begin(const scope::ReadoutSelection &selection, plot::ChannelView view = {}) { values_ = selection; view_ = view; }
    const scope::ReadoutSelection &selection() const { return values_; }
    const char *title() const override { return tr(TextId::MeasurementsTitle); }
    static constexpr unsigned PerChannel = scope::ReadoutSelection::PerChannel;
    static constexpr unsigned BasisRow = (OPENOSC_BOARD == 702 ? 1 : 2) * PerChannel;
    // Short window f/T (GitHub #171): Off, or f and T a window too short resolves from the counter.
    static constexpr unsigned ShortWindowRow = BasisRow + 1;
    unsigned options(unsigned row) const override { return row<BasisRow ? scope::Measurements::Count : row<=ShortWindowRow ? 2 : 0; }
    unsigned option(unsigned row) const override {
        return row<BasisRow ? values_.values[view_.input(row / PerChannel)][row % PerChannel] : row==BasisRow ? unsigned(values_.basis)
             : row==ShortWindowRow ? unsigned(values_.shortWindowCounter) : 0;
    }
    void optionName(unsigned row, unsigned index, char *output, size_t capacity) const override {
        if (row==BasisRow) i18n::copy(output,capacity,index ? TextId::BasisRecord : TextId::BasisScreen);
        else if (row==ShortWindowRow) i18n::copy(output,capacity,index ? TextId::FromCounter : TextId::Off);
        else i18n::copy(output,capacity,index<scope::Measurements::Count ? scope::Measurements::Names[index] : TextId::Count);
    }
    bool choose(unsigned row, unsigned index) override {
        if (index>=options(row)) return false;
        if (row==BasisRow) values_.basis=scope::ReadoutBasis(index);
        else if (row==ShortWindowRow) values_.shortWindowCounter=index!=0;
        else values_.values[view_.input(row / PerChannel)][row % PerChannel]=index;
        return true;
    }
    unsigned count() const override { return ShortWindowRow+1; }
    PropertyKind kind(unsigned) const override { return PropertyKind::Choice; }
    TextId nameId(unsigned row) const override {
        return row==BasisRow ? TextId::MeasureOver : row==ShortWindowRow ? TextId::ShortWindow : TextId::Count;
    }
    void name(unsigned row, char *output, size_t capacity) const override {
        if (row>=BasisRow) PropertyList::name(row, output, capacity);
        else i18n::format<TextId::ChannelReadout>(output, capacity, i18n::Integer(long(row / PerChannel + 1)), i18n::Integer(long(row % PerChannel + 1)));
    }
private:
    scope::ReadoutSelection values_;
    plot::ChannelView view_;
};
} // namespace openosc::ui
