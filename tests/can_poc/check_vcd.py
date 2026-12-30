
import sys
from pathlib import Path


def verify_vcd(filename):

    names = ["CAN_A_TX", "CAN_B_TX", "CAN_BUS"]

    identifiers = {}
    state = dict.fromkeys(names)
    previous = state.copy()

    edges = dict.fromkeys(names, 0)
    before_init_edges = dict.fromkeys(names, 0)
    initial_edges = dict.fromkeys(names, 0)
    verified_edges = dict.fromkeys(names, 0)

    timestamp = 0
    last_timestamp = None
    timestamp_entries = 0
    repeated_timestamps = 0
    backward_timestamps = 0

    checked = 0
    initial_checks = 0
    initialization_timestamp = None

    violations = 0
    unknown_before_init = 0
    unknown_groups = 0
    initialized = False

    def check_state():

        nonlocal checked, initial_checks, violations
        nonlocal previous, initialized, unknown_groups
        nonlocal initialization_timestamp
        nonlocal unknown_before_init

        if state == previous:
            return

        fully_known = all(
            state[name] in ("0", "1")
            for name in names
        )

        # Count binary signal transitions and classify them
        # according to the initialization state.
        for name in names:

            if (
                previous[name] in ("0", "1")
                and state[name] in ("0", "1")
                and previous[name] != state[name]
            ):

                edges[name] += 1

                if not initialized:

                    if fully_known:
                        initial_edges[name] += 1
                    else:
                        before_init_edges[name] += 1

                elif fully_known:
                    verified_edges[name] += 1

        # Verify wired-AND only when all signals are defined.
        if fully_known:

            if initialized:
                checked += 1

            else:
                initial_checks += 1
                initialization_timestamp = timestamp
                initialized = True

            expected = (
                int(state["CAN_A_TX"])
                & int(state["CAN_B_TX"])
            )

            if int(state["CAN_BUS"]) != expected:

                violations += 1

                print(
                    f"Violation at timestamp {timestamp}: "
                    f"A={state['CAN_A_TX']}, "
                    f"B={state['CAN_B_TX']}, "
                    f"BUS={state['CAN_BUS']}"
                )

        elif initialized:

            unknown_groups += 1

        else:

            unknown_before_init += 1

        previous = state.copy()

    with open(filename, "r") as file:

        for raw_line in file:

            line = raw_line.strip()

            if not line:
                continue

            if line.startswith("$var "):

                fields = line.split()

                identifier = fields[3]
                reference = fields[4]

                for name in names:

                    if name in reference:

                        if name in identifiers.values():

                            raise ValueError(
                                f"Duplicate signal: {name}"
                            )

                        identifiers[identifier] = name

            elif line.startswith("#"):

                new_timestamp = int(line[1:])

                timestamp_entries += 1

                if last_timestamp is not None:

                    if new_timestamp == last_timestamp:
                        repeated_timestamps += 1

                    elif new_timestamp < last_timestamp:
                        backward_timestamps += 1

                last_timestamp = new_timestamp

                # Process all changes belonging to the
                # previous timestamp as one group.
                if new_timestamp != timestamp:

                    check_state()
                    timestamp = new_timestamp

            elif line[0].lower() in ("0", "1", "x", "z"):

                value = line[0].lower()
                identifier = line[1:].strip()

                if identifier in identifiers:

                    state[identifiers[identifier]] = value

    check_state()

    if set(identifiers.values()) != set(names):

        raise ValueError("Missing CAN signals")

    print(f"\nFile: {Path(filename).name}")

    print(f"Timestamp entries: {timestamp_entries}")
    print(f"Repeated timestamps: {repeated_timestamps}")
    print(f"Backward timestamps: {backward_timestamps}")

    print(f"Initial state checks: {initial_checks}")
    print(
        f"First fully initialized timestamp: "
        f"{initialization_timestamp}"
    )

    print(
        f"Unknown state groups before initialization: "
        f"{unknown_before_init}"
    )

    print(f"Transition timestamps checked: {checked}")

    for name in names:

        print(f"{name} transitions: {edges[name]}")

    print("\nCAN_BUS transition breakdown:")

    print(
        f"  Before initialization: "
        f"{before_init_edges['CAN_BUS']}"
    )

    print(
        f"  At initialization: "
        f"{initial_edges['CAN_BUS']}"
    )

    print(
        f"  Verified after initialization: "
        f"{verified_edges['CAN_BUS']}"
    )

    print(
        f"\nUnknown states after initialization: "
        f"{unknown_groups}"
    )

    print(f"Wired-AND violations: {violations}")

    passed = (
        initialized
        and checked > 0
        and all(verified_edges.values())
        and backward_timestamps == 0
        and violations == 0
        and unknown_groups == 0
    )

    print("Result:", "PASS" if passed else "FAIL")

    return passed


if __name__ == "__main__":

    if len(sys.argv) < 2:

        sys.exit(
            "Usage: python3 check_vcd.py file.vcd"
        )

    results = [
        verify_vcd(path)
        for path in sys.argv[1:]
    ]

    sys.exit(0 if all(results) else 1)
