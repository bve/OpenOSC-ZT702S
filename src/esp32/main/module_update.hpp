#pragma once
#include "file_mailbox.hpp"
#include "openosc/companion/module_update.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>

namespace openosc::companion {
// The module's update from module_update::File on the instrument: checked against the running
// version, then staged at the end of the application's slot for Recovery to install.
class ModuleUpdate {
public:
    explicit ModuleUpdate(FileMailbox &files) : files_(files) {}
    // The UART loop's ModuleUpdate request: false refuses it.
    bool handle(const Frame &request, Frame &reply, uint32_t now);
private:
    using State = module_update::State;
    static void task(void *self);
    void check();
    void install();
    bool start(State state);
    FileMailbox &files_;
    std::atomic<State> state_{State::Unknown};
    std::atomic<uint8_t> percent_{0};
    module_update::Header header_{};
    uint32_t checkedAt_ = 0;
    bool checked_ = false;
};
}
