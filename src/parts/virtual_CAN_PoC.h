#ifndef PART_CAN_POC_H
#define PART_CAN_POC_H

#include <cstdint>

#include "../lib/board.h"
#include "../lib/part.h"
#include "../devices/can_poc_timer.h"

#define PART_CAN_POC_Name "CAN PoC"

class cpart_CAN_PoC : public part {

public:

    cpart_CAN_PoC(
        const unsigned x,
        const unsigned y,
        const char* name,
        const char* type,
        board* pboard_,
        const int id_);

    ~cpart_CAN_PoC(void);

    void PreProcess(void) override;
    void PostProcess(void) override;
    void Reset(void) override;

    void Process(void) override {
        // CAN processing is handled by timer callbacks.
    }

    void DrawOutput(const unsigned int index) override;

    std::string GetAboutInfo(void) override {
        return "Bit-level CAN proof of concept";
    }

    std::string GetPictureFileName(void) override {
        return "../Common/CAN_PoC.svg";
    }

    std::string GetMapFile(void) override {
        return "../Common/CAN_PoC.map";
    }

    void ConfigurePropertiesWindow(void) override;
    void ReadPropertiesWindow(void) override;

    int PreferencesNumberFields(void) override {
        return 2;
    }

    std::string WritePreferences(void) override;

    int ReadPreferences(std::string value) override;

    unsigned short GetInputId(char* name) override;
    unsigned short GetOutputId(char* name) override;

private:

    enum class Mode : unsigned int {
        SelfTest = 0,
        Continuous = 1,
        Disabled = 2
    };

    can_poc_timer_t<board> engine;

    unsigned char output_pins[3] = {};

    uint32_t bitrate = 125000;

    Mode mode = Mode::SelfTest;

    unsigned int test_stage = 0;

    bool initialized = false;
    bool test_running = false;
    bool halted = false;

    uint64_t next_report = 10000;

    static const char* mode_name(Mode value);

    void report_periodic(const char* reason) const;

    void stop_engine();

    void apply_config(uint32_t speed, Mode new_mode);

    static void publish_signals(
        void* arg,
        const can_poc_bus_t& bus);
};

#endif