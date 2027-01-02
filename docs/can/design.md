
# CAN Simulation Design — Bit-Level Architecture

## Scope

This document proposes the first-release CAN architecture for PICSimLab, based on the accepted PoC (#17) and native CAN investigation (#5).

The initial implementation uses a controller-independent bit-level engine and an external MCP2515 model. Native CAN peripherals and CAN FD are outside the initial scope.

This preliminary outline incorporates the architectural feedback from PR #23 and is intended for review before detailed design and implementation.

## 1. CAN Bus Architecture

Maintain a shared CAN bus registry in the CAN device layer, with one logical bus per bus ID and multiple registered nodes.

Resolve dominant and recessive contributions centrally using wired-AND semantics, with distinct drive and sample phases to eliminate dependence on spare-part processing order.

Logical bus IDs provide connectivity; virtual pins provide signal visibility rather than bus connectivity.

## 2. Bit Timing and Synchronization

Use one instruction-clock-based scheduler per bus. All nodes on the same bus share the simulator clock, bit period and effective sample point.

Hard synchronization occurs at the start-of-frame edge. Resynchronization is deferred because the first release does not model independent oscillator drift within a PICSimLab instance.

Require at least eight instruction ticks per bit and an integer bit period. Quantize the sample point deterministically to the nearest instruction tick and reject incompatible node timing configurations during configuration.

## 3. CAN Frame Engine

Generalize the validated PoC for multi-node arbitration, bit monitoring, bit stuffing, CRC-15, ACK, EOF and intermission.

M1 supports standard, extended and remote frames, including missing-ACK detection and reporting, invalid-frame detection and recovery to a known idle bus state.

Controller-level error counters and missing-ACK handling belong to M5. Full error-frame signalling and bus-off behaviour remain deferred.

## 4. Frame Representation and Node Interface

Use a common frame representation containing the identifier, frame format, remote-frame flag, DLC and payload.

Provide a controller-independent node interface for transmission requests, received frames and transmission outcomes, without exposing MCP2515-specific registers.

The interface remains extensible for future native CAN controllers, CAN FD and the M8 frame-level bridge.

## 5. Simulator Lifecycle

- Initialization: Create or locate the configured bus, register the node and initialize its output to recessive.
- Pause/resume: Freeze simulation-time progression and preserve the current frame and scheduler state.
- Reset: Discard affected pending and in-flight frames, reset node state and release the bus to recessive.
- Firmware reload: Reset the affected controller and CAN communication state before execution resumes.
- Clock change: Stop the affected bus, discard its in-flight communication and revalidate node timing against the new instruction clock before restarting.
- Part addition/removal: Register new nodes in the idle state; release and unregister removed nodes, safely clean up unused bus timers and abort affected transfers.
- Workspace save/restore: Persist configuration only, including bus ID, bitrate and mode. Restore with fresh registrations and an idle bus rather than restoring in-flight frames.

Report unsupported timing configurations with the instruction clock, requested bitrate, available ticks per bit and rejection reason.

### Implementation Constraints

- Do not invoke GUI operations from CAN simulation callbacks or the simulation thread. Display updates use the existing main-thread drawing path with a safe state snapshot.
- Use unsigned int for pin numbers and counts, consistent with the upstream pin API changes. Validate conversions where existing APIs use narrower types.
- Register and unregister timers safely outside active timer callbacks.

## 6. MCP2515 Model

Implement the MCP2515 SPI interface, register model, TX/RX buffers, acceptance filters, operating modes, interrupts and error counters across M2, M3 and M5.

Reuse the existing bitbang_spi infrastructure where applicable and expose TXCAN/RXCAN signals.

Provide an independent MCP2515 oscillator property supporting 8 MHz and 16 MHz crystals. Decode CNF1-CNF3 to obtain the configured CAN bit period and sample point, then convert them to board instruction ticks. Reject non-integer bit periods, configurations below eight ticks per bit and incompatible bus timing using the diagnostic format in Section 5.

## 7. CAN Node Part

Introduce a virtual CAN monitor and sender in M4 using the same controller-independent bit-level node interface as the MCP2515 model.

Support configurable frame transmission, periodic traffic and received-frame display.

Active mode participates in acknowledgment; passive monitoring mode observes traffic without driving the bus.

## 8. Oscilloscope and VCD Visibility

Expose node TX/RX signals and the resolved logical CAN bus through registered virtual pins.

Reuse PICSimLab's existing oscilloscope and VCD infrastructure to observe arbitration, acknowledgment, bit timing and frame waveforms without introducing a separate waveform subsystem.

## 9. Performance

Use the accepted PoC's approximately 0.60-0.91% measured callback wall time per simulated second as an initial engine-level performance reference, not as total CPU overhead.

Retain the target of less than 5% end-to-end simulation overhead, which was not independently established by the PoC.

Reassess engine cost and end-to-end performance during M6 platform integration.

## 10. Educational Acceptance Scenarios

One PICSimLab instance contains one MCU board. The primary first-release scenario is one MCU communicating through an MCP2515 with the virtual CAN Node part.

An optional scenario uses two MCP2515 parts connected to the same logical CAN bus and controlled by one MCU.

Communication between independent MCU boards requires the M8 inter-instance frame-level bridge and is outside the initial release scope.

## 11. Verification and Testing

Reuse the PoC's 12 C++ test suites and six Python VCD regression tests as the initial verification foundation.

Extend coverage for multi-node arbitration, missing ACK, frame formats, timing rejection, lifecycle operations, MCP2515 register access and firmware-driven communication.

Use reproducible workspaces and existing remote-control commands where applicable for integration and multi-instance testing.

## 12. Upstream Integration Notes

Keep the first-release CAN implementation within src/devices and src/parts, with necessary build-system additions. No modifications to core board, spare-part or timer infrastructure are planned.

The shared bus registry, logical bus IDs, per-bus scheduler and lifecycle policies are internal CAN architecture decisions and do not depend on upstream maintainer approval.

During M7 upstream integration, evaluate whether existing pull-up bus mechanisms such as SetPullupBus can provide useful integration for virtual open-drain signal resolution. The initial CAN engine does not depend on this mechanism.
