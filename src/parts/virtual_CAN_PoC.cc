#include "virtual_CAN_PoC.h"

#include <cstdio>

#include "../lib/picsimlab.h"
#include "../lib/spareparts.h"

static PCWProp pcwprop[] = {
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

    engine.detach();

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

void cpart_CAN_PoC::PreProcess(void) {

    if (test_stage >= 4 || test_running)
        return;

    if (!initialized) {

        if (!engine.attach(pboard, bitrate)) {
            printf("[CAN PoC] Timer initialization failed\n");
            test_stage = 4;
            return;
        }

        initialized = true;

        printf("[CAN PoC] Clock: %u Hz | Bitrate: %u\n",
               engine.clock_hz, bitrate);
    }

    can_poc_frame_t frame_a = {0x123, 1, {0xA5}};
    can_poc_frame_t frame_b = {0x321, 1, {0x5A}};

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

        case 3:
            started = engine.start(nullptr, &frame_b);
            break;
    }

    if (!started) {
        printf("[CAN PoC] Failed to start test\n");
        test_stage = 4;
        return;
    }

    test_running = true;
}

void cpart_CAN_PoC::PostProcess(void) {

    if (!test_running || engine.active)
        return;

    unsigned int sender =
        (test_stage == 1 || test_stage == 3) ? 1 : 0;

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

    printf("[CAN PoC] Test %u | ID: 0x%03X | "
           "%u bits | %u callbacks | %s\n",
           test_stage + 1,
           static_cast<unsigned int>(expected_id),
           engine.bits,
           engine.callbacks,
           passed ? "PASS" : "FAIL");

    test_running = false;

    if (!passed) {
        test_stage = 4;
        return;
    }

    test_stage++;

    if (test_stage == 4) {
        printf("[CAN PoC] All four tests passed\n");
    }
}

void cpart_CAN_PoC::Reset(void) {

    engine.detach();

    initialized = false;
    test_running = false;
    test_stage = 0;

    for (unsigned int i = 0; i < 3; i++) {
        if (output_pins[i])
            SpareParts.WritePin(output_pins[i], 1);
    }
}

void cpart_CAN_PoC::DrawOutput(const unsigned int index) {
    (void)index;
}

void cpart_CAN_PoC::ConfigurePropertiesWindow(void) {}

void cpart_CAN_PoC::ReadPropertiesWindow(void) {}

std::string cpart_CAN_PoC::WritePreferences(void) {
    return std::to_string(bitrate);
}

int cpart_CAN_PoC::ReadPreferences(std::string value) {

    unsigned int speed = 0;

    if (sscanf(value.c_str(), "%u", &speed) != 1)
        return 0;

    if (speed != 125000 && speed != 500000)
        return 0;

    if (bitrate != speed) {
        bitrate = speed;
        Reset();
    }

    return 1;
}

unsigned short cpart_CAN_PoC::GetInputId(char* name) {
    (void)name;
    return 0;
}

unsigned short cpart_CAN_PoC::GetOutputId(char* name) {
    (void)name;
    return 0;
}

part_init(PART_CAN_POC_Name, cpart_CAN_PoC, "Virtual");