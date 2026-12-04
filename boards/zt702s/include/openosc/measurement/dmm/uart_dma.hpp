#pragma once
#include "openosc/measurement/dmm/meter_commands.hpp"
#include "openosc/platform/resources.hpp"

namespace openosc::dmm {
// The multimeter chip on USART1 at 9600 baud, by interrupt (drivers/board.c); no DMA.
class UartDma final : public CommandPort {
public:
    explicit UartDma(PeripheralResources &) {}
    bool start();
    bool stop() { status_ = txStatus_ = DataStatus::NoData; return true; }
    bool read(uint8_t &byte);
    bool send(CommandGroup group, uint32_t nowMs) override;
    void service(uint32_t nowMs);
    DataStatus status() const { return status_; }
    DataStatus txStatus() const override { return txStatus_; }
    uint32_t errors() const { return 0; }
    uint32_t overflows() const;

private:
    uint32_t txAt_ = 0, overflowsAt_ = 0;
    DataStatus status_ = DataStatus::NoData, txStatus_ = DataStatus::NoData;
};
} // namespace openosc::dmm
