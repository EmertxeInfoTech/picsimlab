#include "virtual_CAN_PoC.h"

#include <cstdio>
#include <cstring>

#include "../lib/picsimlab.h"
#include "../lib/spareparts.h"

static PCWProp pcwprop[] = {
    {PCW_COMBO, "Bitrate"},
    {PCW_COMBO, "Mode"},
    {PCW_LABEL, "CAN_A_TX,Output"},
    {PCW_LABEL, "CAN_B_TX,Output"},
    {PCW_LABEL, "CAN_BUS,Output"},
    {PCW_END, ""}
};

cpart_CAN_PoC::cpart_CAN_PoC(
    const unsigned x,
    const unsigned y,
    const char* name,
    const char* type,
    board* pboard_,
    const int id_)
    : part(x, y, name, type, pboard_, id_) {

    X = x;
    Y = y;

    always_update = 0;

    ReadMaps();

    BitmapId = -1;

    LoadPartImage();

    output_pins[0] =
        SpareParts.RegisterIOpin("CAN_A_TX");

    output_pins[1] =
        SpareParts.RegisterIOpin("CAN_B_TX");

    output_pins[2] =
        SpareParts.RegisterIOpin("CAN_BUS");

    for (unsigned int i = 0; i < 3; i++) {

        if (output_pins[i])
            SpareParts.WritePin(output_pins[i], 1);
    }

    engine.observe = publish_signals;
    engine.observer_arg = this;

    SetPCWProperties(pcwprop);

    PinCount = 0;
    Pins = nullptr;
}

cpart_CAN_PoC::~cpart_CAN_PoC(void) {

    stop_engine();

    for (unsigned int i = 0; i < 3; i++) {

        if (output_pins[i])
            SpareParts.UnregisterIOpin(output_pins[i]);
    }

    if (BitmapId >= 0) {

        SpareParts.CanvasCmd({
            .partn = id,
            .cmd = CC_FREEBITMAP,
            .FreeBitmap{BitmapId}
        });
    }

    SpareParts.CanvasCmd({
        .partn = id,
        .cmd = CC_DESTROY
    });
}

const char* cpart_CAN_PoC::mode_name(Mode value) {

    switch (value) {

        case Mode::SelfTest:
            return "Self-test";

        case Mode::Continuous:
            return "Continuous";

        case Mode::Disabled:
            return "Disabled";
    }

    return "Disabled";
}

void cpart_CAN_PoC::publish_signals(
    void* arg,
    const can_poc_bus_t& bus) {

    auto* p = static_cast<cpart_CAN_PoC*>(arg);

    if (p->output_pins[0])
        SpareParts.WritePin(
            p->output_pins[0], bus.tx[0]);

    if (p->output_pins[1])
        SpareParts.WritePin(
            p->output_pins[1], bus.tx[1]);

    if (p->output_pins[2])
        SpareParts.WritePin(
            p->output_pins[2], bus.level);
}

void cpart_CAN_PoC::report_periodic(
    const char* reason) const {

    printf(
        "[CAN PoC] Continuous %s | "
        "Bitrate: %u | "
        "Started: %llu | "
        "Completed: %llu | "
        "ACKed: %llu | "
        "Errors: %llu | "
        "Timer callbacks: %llu | "
        "Timed callbacks: %llu | "
        "Profile every: %u | "
        "Sim ticks: %llu | "
        "Sim seconds: %.6f | "
        "Measured callback us: %.3f | "
        "CAN us/sim s: %.3f\n",

        reason,
        static_cast<unsigned int>(bitrate),

        static_cast<unsigned long long>(
            engine.periodic_started),

        static_cast<unsigned long long>(
            engine.periodic_completed),

        static_cast<unsigned long long>(
            engine.periodic_acked),

        static_cast<unsigned long long>(
            engine.periodic_errors),
        static_cast<unsigned long long>(
            engine.profile_callbacks),
        static_cast<unsigned long long>(
            engine.profile_samples),
        engine.profile_every,
        static_cast<unsigned long long>(
            engine.profile_sim_ticks),
        engine.profile_sim_seconds(),
        engine.profile_elapsed_us(),
        engine.profile_us_per_sim_second());

    fflush(stdout);
}

void cpart_CAN_PoC::stop_engine() {

    if (initialized &&
        mode == Mode::Continuous &&
        !halted &&
        engine.periodic_started > 0) {

        report_periodic("stopped");
    }

    engine.detach();
}

void cpart_CAN_PoC::PreProcess(void) {

    if (mode == Mode::Disabled || halted)
        return;

    if (mode == Mode::SelfTest &&
        (test_stage >= 3 || test_running))
        return;

    if (!initialized) {

        if (!engine.attach(pboard, bitrate)) {

            printf(
                "[CAN PoC] Timer initialization failed\n");

            halted = true;

            return;
        }

        initialized = true;

        printf(
            "[CAN PoC] Clock: %u Hz | "
            "Bitrate: %u | Mode: %s\n",

            engine.clock_hz,
            bitrate,
            mode_name(mode));

        if (mode == Mode::Continuous) {

            if (!engine.start_periodic()) {

                printf(
                    "[CAN PoC] Periodic start failed\n");

                engine.detach();

                halted = true;

                return;
            }

            printf(
                "[CAN PoC] Continuous traffic started | "
                "Period: 1000 us\n");

            return;
        }
    }

    if (mode == Mode::Continuous)
        return;

    can_poc_frame_t frame_a = {
        0x123, 1, {0xA5}
    };

    can_poc_frame_t frame_b = {
        0x321, 1, {0x5A}
    };

    bool started = false;

    switch (test_stage) {

        case 0:
            started = engine.start(&frame_a, nullptr);
            break;

        case 1:
            started = engine.start(nullptr, &frame_b);
            break;

        case 2:
            started = engine.start(&frame_a, &frame_b);
            break;

    }

    if (!started) {

        printf("[CAN PoC] Failed to start test\n");

        halted = true;

        return;
    }

    test_running = true;
}

void cpart_CAN_PoC::PostProcess(void) {

    if (mode == Mode::Disabled || halted)
        return;

    // Continuous-mode verification and reporting.
    if (mode == Mode::Continuous) {

        if (!initialized)
            return;

        if (!engine.periodic) {

            report_periodic("failed");

            halted = true;

            return;
        }

        // Report once per 10,000 completed frames.
        if (engine.periodic_completed >= next_report) {

            report_periodic("running");

            next_report =
                (engine.periodic_completed / 10000 + 1)
                * 10000;
        }

        return;
    }

    // Three-stage communication and arbitration self-test.
    if (!test_running || engine.active)
        return;

    unsigned int sender =
        (test_stage == 1) ? 1 : 0;

    unsigned int receiver = 1 - sender;

    const auto& tx = engine.nodes[sender];

    const auto& rx = engine.nodes[receiver].rx;

    uint16_t expected_id =
        sender == 0 ? 0x123 : 0x321;

    uint8_t expected_data =
        sender == 0 ? 0xA5 : 0x5A;

    bool passed =
        tx.tx_done &&
        tx.tx_acked &&
        !tx.tx_error &&
        !tx.tx_lost_arbitration &&
        rx.state == CAN_POC_RX_COMPLETE &&
        rx.frame.id == expected_id &&
        rx.frame.dlc == 1 &&
        rx.frame.data[0] == expected_data;

    if (test_stage == 2) {

        passed = passed &&
            engine.nodes[receiver].tx_lost_arbitration &&
            !engine.nodes[receiver].tx_error;
    }

    printf(
        "[CAN PoC] Test %u | ID: 0x%03X | "
        "%u bits | %u callbacks | %s\n",

        test_stage + 1,
        static_cast<unsigned int>(expected_id),
        engine.bits,
        engine.callbacks,
        passed ? "PASS" : "FAIL");

    test_running = false;

    if (!passed) {

        halted = true;

        return;
    }

    test_stage++;

    if (test_stage == 3) {

        printf("[CAN PoC] All three tests passed\n");
    }
}

void cpart_CAN_PoC::Reset(void) {

    stop_engine();

    initialized = false;
    test_running = false;
    halted = false;

    test_stage = 0;

    next_report = 10000;

    for (unsigned int i = 0; i < 3; i++) {

        if (output_pins[i])
            SpareParts.WritePin(output_pins[i], 1);
    }
}

void cpart_CAN_PoC::apply_config(
    uint32_t speed,
    Mode new_mode) {

    if (bitrate != speed || mode != new_mode) {

        // Stop the previous configuration first.
        Reset();

        bitrate = speed;
        mode = new_mode;

        printf(
            "[CAN PoC] Configuration | "
            "Bitrate: %u | Mode: %s\n",

            bitrate,
            mode_name(mode));
    }
}

void cpart_CAN_PoC::DrawOutput(
    const unsigned int index) {

    (void)index;
}

void cpart_CAN_PoC::ConfigurePropertiesWindow(void) {

    SpareParts.WPropCmd(
        "combo1",
        PWA_COMBOSETITEMS,
        "125000,500000,");

    SpareParts.WPropCmd(
        "combo1",
        PWA_COMBOSETTEXT,
        std::to_string(bitrate).c_str());

    SpareParts.WPropCmd(
        "combo2",
        PWA_COMBOSETITEMS,
        "Self-test,Continuous,Disabled,");

    SpareParts.WPropCmd(
        "combo2",
        PWA_COMBOSETTEXT,
        mode_name(mode));
}

void cpart_CAN_PoC::ReadPropertiesWindow(void) {

    char speed_text[64] = {};
    char mode_text[64] = {};

    SpareParts.WPropCmd(
        "combo1",
        PWA_COMBOGETTEXT,
        NULL,
        speed_text);

    SpareParts.WPropCmd(
        "combo2",
        PWA_COMBOGETTEXT,
        NULL,
        mode_text);

    uint32_t speed;

    if (strcmp(speed_text, "125000") == 0)
        speed = 125000;

    else if (strcmp(speed_text, "500000") == 0)
        speed = 500000;

    else
        return;

    Mode new_mode;

    if (strcmp(mode_text, "Self-test") == 0)
        new_mode = Mode::SelfTest;

    else if (strcmp(mode_text, "Continuous") == 0)
        new_mode = Mode::Continuous;

    else if (strcmp(mode_text, "Disabled") == 0)
        new_mode = Mode::Disabled;

    else
        return;

    apply_config(speed, new_mode);
}

std::string cpart_CAN_PoC::WritePreferences(void) {

    return std::to_string(bitrate) + "," +
        std::to_string(
            static_cast<unsigned int>(mode));
}

int cpart_CAN_PoC::ReadPreferences(std::string value) {

    unsigned int speed = 0;
    unsigned int selected_mode = 0;
    char extra;

    // Support legacy preferences containing only bitrate.
    if (value.find(',') == std::string::npos) {

        if (sscanf(value.c_str(), "%u %c",
                   &speed, &extra) != 1)
            return 0;

    } else {

        if (sscanf(value.c_str(), "%u,%u %c",
                   &speed, &selected_mode, &extra) != 2)
            return 0;
    }

    if (speed != 125000 && speed != 500000)
        return 0;

    if (selected_mode > 2)
        return 0;

    apply_config(
        speed,
        static_cast<Mode>(selected_mode));

    // Legacy configurations receive the default Self-test mode.
    return PreferencesNumberFields();
}

unsigned short cpart_CAN_PoC::GetInputId(char* name) {

    (void)name;

    return 0;
}

unsigned short cpart_CAN_PoC::GetOutputId(char* name) {

    (void)name;

    return 0;
}

part_init(
    PART_CAN_POC_Name,
    cpart_CAN_PoC,
    "Virtual");
