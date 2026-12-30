
# CAN Simulation Design — Bit-Level Architecture

## Scope

This document proposes the first-release CAN architecture for PICSimLab, based on the accepted PoC (#17) and native CAN investigation (#5). The initial implementation uses a controller-independent bit-level engine and an external MCP2515 model; native CAN peripherals and CAN FD are outside the initial scope.

This is a preliminary design outline for review before detailed design and implementation.

## 1. CAN Bus Architecture

Use a shared logical CAN bus identified by bus ID, supporting multiple registered nodes. Resolve dominant and recessive contributions centrally using wired-AND semantics, with separate drive and sample phases to avoid dependence on spare-part processing order.

Use MCU pins for controller-facing signals and virtual pins for CAN signal visibility.

## 2. Bit Timing and Synchronization

Prefer one scheduler per bus using PICSimLab's existing instruction-clock timers, rather than independent per-node timers. Define hard synchronization, resynchronization, sample-point selection, bitrate presets and the minimum eight instruction ticks per bit.

Document supported clock/bitrate combinations, integer reload conversion and the policy for incompatible node timing configurations.

## 3. CAN Frame Engine

Generalize the validated PoC for multi-node arbitration, bit monitoring, stuffing, CRC-15, ACK, EOF and intermission. Extend M1 coverage to standard, extended and remote frames, including recovery to a known idle bus state.

Full error-frame signalling and bus-off behaviour remain deferred; controller error counters and missing-ACK behaviour are addressed in M5.

## 4. Frame Representation and Node Interface

Define a common frame representation and controller-independent node interface for transmission requests, received frames and transmission outcomes.

Keep frame-level interfaces extensible for future native controllers, CAN FD and the M8 bridge without coupling them to MCP2515-specific registers.

## 5. Simulator Lifecycle

Define CAN behaviour during initialization, pause/resume, reset, firmware reload, clock changes, part addition/removal and workspace save/restore.

Use stable node registrations, safe timer cleanup and recessive bus release. Revalidate timing after clock changes and report unsupported configurations with the clock, requested bitrate and available ticks per bit.

## 6. MCP2515 Model

Implement the MCP2515 SPI instruction set, register model, TX/RX buffers, acceptance filters, operating modes, interrupts and error counters across M2, M3 and M5.

Evaluate reuse of the existing `bitbang_spi` peripheral infrastructure, expose TXCAN/RXCAN, and translate CNF1–3 settings into supported CAN timing.

## 7. CAN Node Part

Introduce a virtual CAN monitor and sender in M4, using the same bit-level node interface as the MCP2515 model.

Provide configurable frame transmission, periodic traffic, received-frame display and explicit acknowledgment or passive monitoring behaviour.

## 8. Oscilloscope and VCD Visibility

Expose node transmission/reception signals and the resolved CAN bus through registered virtual pins.

Reuse PICSimLab's existing oscilloscope and VCD infrastructure for observing arbitration, acknowledgment, bit timing and frame-level waveforms.

## 9. Performance

Use the PoC's approximately 0.60–0.91% measured callback processing cost per simulated second as the initial performance baseline.

Retain the target of less than 5% end-to-end overhead, while documenting that the PoC did not independently establish this target. Reassess performance during M6 platform integration.

## 10. Educational Acceptance Scenarios

Define acceptance scenarios for MCU-to-virtual-node communication and communication between two MCU endpoints, with the supported two-MCU topology to be confirmed.

For M8, introduce a frame-level bridge between PICSimLab instances without changing the local bit-level engine.

## 11. Verification and Testing

Reuse the PoC's 12 C++ test suites and six Python VCD regression tests. Extend coverage for multiple nodes, synchronization, lifecycle operations, MCP2515 register access and end-to-end firmware communication.

Evaluate existing remote-control commands such as `loadworkspace`, `spgetpos` and `spsetpos` for reproducible workspace and multi-instance testing.

## 12. Open Questions for the Maintainer

- Should shared CAN buses be managed by a central registry,
  and is one scheduler per bus the preferred timing model?
- Should CAN connectivity use logical bus IDs, with virtual
  pins reserved for signal observation?
- How should incompatible node timing configurations,
  lifecycle events and workspace restoration be handled?
- What is the supported two-MCU topology before M8, and
  what are the precise error-handling boundaries for M1
  and M5?
