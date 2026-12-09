#include "module_update.hpp"
#include "ota/boot.hpp"
#include "ota/staged.hpp"
#include "ota/web_network.hpp"
#include "target.hpp"
#include "esp_app_desc.h"
#include "esp_flash.h"
#include "esp_flash_internal.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_rom_crc.h"
#include <algorithm>
#include <cstring>

namespace openosc::companion {
namespace {
using files::Operation;
using files::Status;
using module_update::Header;

// One file of the instrument, read in order over the link, in a session of its own.
class Reader {
public:
    Reader(FileMailbox &mailbox, TickType_t wait) : mailbox_(mailbox), claimed_(mailbox.claim(wait)) {
        if (claimed_) mailbox_.active(true);
    }
    ~Reader() {
        if (!claimed_) return;
        if (answered_) call(Operation::Close);
        mailbox_.active(false);
        mailbox_.release();
    }
    Status call(Operation op, const uint8_t *data = nullptr, unsigned size = 0) {
        if (!claimed_ || !mailbox_.call(op, data, size, reply_, true) || reply_.size < 2) return Status::Busy;
        answered_ = true;
        return Status(reply_.data[1]);
    }
    Status open(uint32_t &size) {
        uint8_t path[files::Chunk];
        const unsigned length = sizeof module_update::File - 1;
        static_assert(sizeof module_update::File < sizeof path);
        path[0] = 128; // Slot 0, its first part.
        std::memcpy(path + 1, module_update::File, length);
        auto result = call(Operation::Path, path, length + 1);
        if (result == Status::Ok) result = call(Operation::Download);
        if (result == Status::Ok && reply_.size != 6) result = Status::Io;
        if (result == Status::Ok) size = get32(reply_.data + 2);
        used_ = have_ = 0;
        return result;
    }
    bool read(void *out, size_t bytes) {
        auto *to = static_cast<uint8_t *>(out);
        while (bytes) {
            if (used_ == have_) {
                if (call(Operation::Read) != Status::Ok || reply_.size <= 2) return false;
                used_ = 2;
                have_ = reply_.size;
            }
            const size_t take = std::min<size_t>(bytes, have_ - used_);
            std::memcpy(to, reply_.data + used_, take);
            to += take; used_ += take; bytes -= take;
        }
        return true;
    }
private:
    FileMailbox &mailbox_;
    const bool claimed_;
    Frame reply_{};
    unsigned used_ = 0, have_ = 0;
    bool answered_ = false;
};
}

bool ModuleUpdate::handle(const Frame &request, Frame &reply, uint32_t now) {
    if (request.size != 1 || request.data[0] > 1) return false;
    const auto state = state_.load();
    if (request.data[0]) {
        if (state != State::Available || !start(State::Staging)) return false;
    } else if ((state == State::Unknown || state == State::None || state == State::Failed) &&
               (!checked_ || now - checkedAt_ >= 10000)) { // A file can arrive at any time.
        checked_ = true;
        checkedAt_ = now;
        start(State::Checking);
    }
    reply.data[1] = uint8_t(state_.load());
    reply.data[2] = percent_.load();
    const auto length = strnlen(header_.version, module_update::VersionBytes);
    std::memcpy(reply.data + 3, header_.version, length);
    reply.size = 3 + length;
    return true;
}

bool ModuleUpdate::start(State state) {
    const auto previous = state_.exchange(state);
    percent_ = 0;
    if (xTaskCreate(task, "module_update", 4096, this, 1, nullptr) == pdPASS) return true;
    state_ = previous;
    return false;
}

void ModuleUpdate::task(void *self) {
    auto &update = *static_cast<ModuleUpdate *>(self);
    if (update.state_ == State::Checking) update.check();
    else update.install();
    vTaskDelete(nullptr);
}

void ModuleUpdate::check() {
    Header header{};
    uint32_t size = 0;
    Status opened;
    bool read = false;
    {
        Reader file(files_, 0); // A web file operation goes first: checked again later.
        opened = file.open(size);
        read = opened == Status::Ok && file.read(&header, sizeof header);
    }
    if (opened == Status::Missing) { state_ = State::None; return; }
    if (!read) { state_ = State::Unknown; return; } // Busy: asked again later.
    // A file for another chip or version only: one for this application is not offered.
    const bool usable = header.magic == module_update::Magic && header.chip == ChipId && header.packed &&
                        size == sizeof header + header.packed;
    const auto *running = esp_app_get_description();
    if (usable && strncmp(header.version, running->version, module_update::VersionBytes)) {
        header_ = header;
        state_ = State::Available;
        return;
    }
    if (usable) { // Installed: the file is done with.
        Reader file(files_, pdMS_TO_TICKS(5000));
        uint8_t path[files::Chunk];
        path[0] = 128;
        std::memcpy(path + 1, module_update::File, sizeof module_update::File - 1);
        if (file.call(Operation::Path, path, sizeof module_update::File) == Status::Ok) file.call(Operation::Remove);
    }
    state_ = State::None;
}

void ModuleUpdate::install() {
    const auto *slot = ota::companion();
    esp_partition_pos_t position{slot ? slot->address : 0, slot ? slot->size : 0};
    esp_image_metadata_t running{};
    const size_t sector = slot ? slot->erase_size : 0;
    const size_t record = slot ? slot->size - sector : 0;
    const auto &h = header_;
    const size_t offset = h.packed < record ? (record - h.packed) / sector * sector : 0;
    // The deflate goes above the running image and Recovery's output stays below it. Each sector is erased
    // just before it is written: one long erase keeps the cache off for seconds and stalls the link.
    // The running slot is a dangerous write region for the flash driver: allowed while staging, as
    // esp_ota_begin does for the bootloader, since the area lies above the running image.
    esp_flash_set_dangerous_write_protection(esp_flash_default_chip, false);
    bool staged = slot && esp_ota_get_running_partition() == slot && sector &&
                  esp_image_get_metadata(&position, &running) == ESP_OK &&
                  offset >= running.image_len && h.application <= offset &&
                  esp_partition_erase_range(slot, record, sector) == ESP_OK;
    if (staged) {
        Reader file(files_, pdMS_TO_TICKS(5000));
        Header again{};
        uint32_t size = 0, crc = 0;
        staged = file.open(size) == Status::Ok && file.read(&again, sizeof again) && !std::memcmp(&again, &h, sizeof h);
        uint8_t bytes[512];
        for (uint32_t at = 0; staged && at < h.packed;) {
            const size_t take = std::min<size_t>(sizeof bytes, h.packed - at);
            staged = file.read(bytes, take) && ((offset + at) % sector ||
                     esp_partition_erase_range(slot, offset + at, sector) == ESP_OK) &&
                     esp_partition_write(slot, offset + at, bytes, take) == ESP_OK;
            crc = esp_rom_crc32_le(crc, bytes, take);
            at += take;
            percent_ = uint8_t(uint64_t(at) * 100 / h.packed);
        }
        ota::Staged s{ota::StagedMagic, uint32_t(offset), h.packed, h.application, crc, 0};
        s.check = ota::stagedCheck(s);
        staged = staged && crc == h.crc && esp_partition_write(slot, record, &s, sizeof s) == ESP_OK;
    }
    if (!staged || !ota::selectRecovery()) {
        if (slot) esp_partition_erase_range(slot, record, sector);
        esp_flash_set_dangerous_write_protection(esp_flash_default_chip, true);
        state_ = State::Failed;
        return;
    }
    esp_flash_set_dangerous_write_protection(esp_flash_default_chip, true);
    // Back on the same network once Recovery installed it, as after an update from the web page.
    ota::WebNetwork network;
    if (ota::captureWebNetwork(network)) ota::saveWebNetwork(network);
    ota::restartOnNetwork();
}
}
