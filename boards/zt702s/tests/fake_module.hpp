// build.py --fake-module only: answers as the ESP32-C3's firmware would, from the frames that really went out on PA14.
// It opens a SCPI session (*IDN?, SYST:MEM?, a screenshot) and browses the files, and keeps what came back in fake_log.
// Read it with tools/wirefake.py. A program that opens the USB port ends the session, as with the real module.
#pragma once
#include "openosc/companion/file_wire.hpp"
#include "openosc/companion/protocol.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/scratch.hpp"
#include <cstdlib>
#include <cstring>
#include <new>

struct FakeLog {
    uint32_t frames, bad, streams, loops, shotBytes, shotMs, files, fileBytes, fileErrors, sessionsLost, lastError, filesRead, filesReadBytes;
    char idn[64], mem[48], name[24];
};
extern "C" { __attribute__((used)) FakeLog fake_log; }
namespace openosc::companion {
class FakeModule {
public:
    void answer(const uint8_t *bytes, unsigned size, Frame &reply) {
        struct Space { Receiver receiver; LongFrame longFrame; Frame frame; };
        static_assert(sizeof(Space) <= Scratch::Bytes);
        Scratch::enter(Scratch::Owner::None);
        auto &s = *new (Scratch::memory()) Space;
        for (; size; --size)
            switch (s.receiver.feed(*bytes++, s.frame, s.longFrame)) {
            case Receiver::Kind::Frame:
                if (s.frame.command == Command::FetchReply) { if (held_.size) reply = held_; }
                else { ++fake_log.frames; request(s.frame); }
                break;
            case Receiver::Kind::Long:
                ++fake_log.frames; ++fake_log.streams;
                if (s.longFrame.sequence == held_.sequence && held_.command == Command::Stream) break; // Sent again.
                take(s.longFrame.data + 3, s.longFrame.size - 3);
                begin(s.longFrame.sequence, Command::Stream);
                held_.data[1] = session(s.longFrame.data[2]); held_.data[2] = 0; held_.data[3] = 0x10; held_.size = 4;
                input(s.longFrame.data[1]);
                break;
            default: break;
            }
        if (!reply.size) ++fake_log.bad;
    }
private:
    void begin(uint8_t sequence, Command command) { held_ = {}; held_.sequence = sequence; held_.command = command; held_.size = 1; }
    uint8_t session(uint8_t refused) {
        if (refused) { ++fake_log.sessionsLost; step_ = 0; expect_ = 0; session_ = 0; retryAt_ = Board::milliseconds() + 1000; }
        if (!session_ && int32_t(Board::milliseconds() - retryAt_) >= 0) session_ = ++lastSession_ ? lastSession_ : ++lastSession_;
        return session_;
    }
    void request(const Frame &f) {
        if (f.sequence == held_.sequence && f.command == held_.command) return;
        begin(f.sequence, f.command);
        auto *d = held_.data;
        switch (f.command) {
        case Command::Hello: case Command::Status:
            d[1] = uint8_t(Mode::Station); d[2] = uint8_t(Flag::Connected | Flag::Tcp | Flag::FileRequest); d[3] = 15; d[4] = ScpiSession;
            put32(d + 5, 0x0A01A8C0); std::memcpy(d + NetworkNameOffset, "SIMULATED", 9);
            held_.size = NetworkNameOffset + 9;
            break;
        case Command::Link: d[1] = LinkVersion; d[2] = f.data[1]; held_.size = 3; break;
        case Command::Exchange:
            if (f.size > 3) take(f.data + 3, f.size - 3);
            d[1] = session(f.data[2]); d[2] = 200; held_.size = 3;
            input(f.data[1]);
            break;
        case Command::FileExchange: file(f); break;
        default: break;
        }
    }
    void input(unsigned allowance) {
        if (expect_ || !allowance || !session_) return;
        static constexpr const char *lines[] = {"*IDN?\n", "SYST:MEM?\n", "HCOP:DATA?\n"};
        std::strcpy(reinterpret_cast<char *>(held_.data) + held_.size, lines[step_]);
        held_.size = uint8_t(held_.size + std::strlen(lines[step_]));
        expect_ = step_ == 2 ? ~0U : 1; got_ = 0; head_[0] = 0; at_ = Board::milliseconds();
    }
    void take(const uint8_t *p, unsigned n) {
        for (; n && expect_; --n, ++p) {
            if (step_ < 2) {
                char *const out = step_ ? fake_log.mem : fake_log.idn;
                const unsigned room = step_ ? sizeof fake_log.mem : sizeof fake_log.idn;
                if (*p == '\n') { out[got_ < room ? got_ : room - 1] = 0; expect_ = 0; ++step_; }
                else if (got_ < room) out[got_++] = char(*p);
                continue;
            }
            if (got_ < 9) head_[got_] = char(*p);
            if (++got_ == 9) { const unsigned digits = head_[1] - '0'; head_[2 + (digits < 7 ? digits : 7)] = 0; expect_ = 2 + digits + unsigned(std::atoi(head_ + 2)) + 1; }
            if (got_ == expect_) { fake_log.shotBytes = got_; fake_log.shotMs = Board::milliseconds() - at_; ++fake_log.loops; expect_ = 0; step_ = 0; }
        }
    }
    void ask(files::Operation op, const void *data = nullptr, unsigned size = 0) {
        id_ = uint8_t(id_ + 1 ? id_ + 1 : 1); op_ = op;
        held_.data[1] = id_; held_.data[2] = uint8_t(op);
        if (size) std::memcpy(held_.data + 3, data, size);
        held_.size = uint8_t(3 + size);
        asked_ = held_;
    }
    void path(bool file) {
        char text[90] = "\x80/openosc/SCREENSHOTS";
        if (file) { std::strcat(text, "/"); std::strcat(text, fake_log.name); }
        ask(files::Operation::Path, text, unsigned(std::strlen(text)));
    }
    // One file after another: the folder is listed, its last file is read whole.
    void file(const Frame &f) {
        using Op = files::Operation; using Status = files::Status;
        if (f.size < 2 || f.data[0] != id_) { // No answer yet: the same request again.
            if (!id_) path(false);
            else { std::memcpy(held_.data, asked_.data, asked_.size); held_.size = asked_.size; }
            return;
        }
        const auto status = Status(f.data[1]);
        switch (op_) {
        case Op::Path: ask(reading_ ? Op::Download : Op::List); if (status != Status::Ok) { ++fake_log.fileErrors; fake_log.lastError = unsigned(op_) << 8 | unsigned(status); }; break;
        case Op::List: if (status != Status::Ok) { ++fake_log.fileErrors; fake_log.lastError = unsigned(op_) << 8 | unsigned(status); }; fake_log.files = 0; ask(Op::Next); break;
        case Op::Next:
            if (status == Status::Ok) {
                ++fake_log.files;
                const unsigned n = f.size - 8 < int(sizeof fake_log.name) ? f.size - 8 : sizeof fake_log.name - 1;
                std::memcpy(fake_log.name, f.data + 8, n); fake_log.name[n] = 0;
                ask(Op::Next);
            } else if (status == Status::Skip) ask(Op::Next);
            else { reading_ = fake_log.files != 0; ask(Op::Close); }
            break;
        case Op::Download: if (status != Status::Ok) { { ++fake_log.fileErrors; fake_log.lastError = unsigned(op_) << 8 | unsigned(status); } reading_ = false; ask(Op::Close); } else { fake_log.fileBytes = 0; ask(Op::Read); } break;
        case Op::Read:
            fake_log.fileBytes += f.size - 2;
            if (f.size > 2 && status == Status::Ok) ask(Op::Read); else { reading_ = false; if (f.size <= 2) { ++fake_log.filesRead; fake_log.filesReadBytes = fake_log.fileBytes; } ask(Op::Close); }
            break;
        default: path(reading_); break; // Closed.
        }
    }
    Frame held_{}, asked_{};
    unsigned step_ = 0, expect_ = 0, got_ = 0;
    uint32_t at_ = 0;
    char head_[12]{};
    uint32_t retryAt_ = 0;
    uint8_t id_ = 0, session_ = 0, lastSession_ = 0;
    files::Operation op_{};
    bool reading_ = false;
};
} // namespace openosc::companion
