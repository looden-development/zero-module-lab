# Hardware safety

These rules are mandatory for design, implementation, testing and compatibility claims.
Physical hardware access requires separate explicit authorization. ZML-05 development
is limited to software implementation and fixture-based testing. Documentation and
software tests do not authorize a connection, transaction or device configuration change.

## Verify before implementation or connection

- Consult official Cardputer Zero and module documentation, schematics and relevant
  component datasheets for the exact hardware variants and revisions.
- Verify pinout, connector orientation, supply and logic voltages, current limits,
  bus ownership, interface selection, pull-ups and any required level conversion.
  Respect all electrical and connector limitations. A matching plug does not prove compatibility.
- Verify actual interfaces, protocols and capabilities rather than assuming that
  similarly named modules or earlier Cardputer products behave alike.
- Identify internal peripherals, shared buses and shared control lines. Protect
  display, keyboard, power management and other internal functions from interference.
  Do not seize a bus, change routing, reset shared devices or alter power controls blindly.
- If the documentation or electrical compatibility is uncertain, stop the hardware
  operation and resolve the uncertainty before proceeding.

Official starting references:

- [M5Stack Cardputer Zero documentation](https://docs.m5stack.com/en/CardputerZero)
- [M5Stack Unit ENV-II documentation](https://docs.m5stack.com/en/unit/Unit_ENV-II)
- [M5Stack product documentation](https://docs.m5stack.com/en/)

Recheck the applicable official documentation when implementing each module.
These references are not project compatibility verification or wiring instructions.

## Safe communication

- No blind I2C scanning or probing of unknown devices. Do not use broad scans or
  generic probing transactions to discover arbitrary connected hardware.
- No arbitrary register writes. Use validated module-specific transactions based
  on the exact device documentation, with known purpose and expected effects.
- An I2C address alone does not establish device identity. Manual module selection
  supplies context but does not itself validate the connected device.
- Restrict detection to documented, validated operations for an explicitly selected
  and compatible module. Do not probe other addresses or devices as a fallback.
- Use bounded retries, appropriate timeouts and controlled polling rates. Avoid bus
  saturation, unbounded loops and automatic retries of operations with unsafe side effects.
- Handle disconnections, partial transfers, invalid responses and communication
  failures safely. Stop affected operations, report clear errors and mark stale data;
  do not continue output commands using an uncertain connection or device state.
- Do not assume hot-plug compatibility. Follow the exact platform/module requirements
  and power down before connection changes unless official documentation explicitly
  permits the specific setup and the operation is authorized. Cap modules must be
  inserted or removed with the Cardputer Zero powered off, per its official documentation.
- Do not change persistent device configuration, calibration, stored settings or
  firmware without explicit user consent for the specific change.
- Obtain explicit authorization for physical testing. Apply module-specific safety
  limits and safe output states; do not energize outputs or transmit RF/IR merely
  because a module is selected. A test plan must account for each module's hazards.

## Support status and evidence

| Status | Required meaning |
| --- | --- |
| Planned | Not implemented. |
| Experimental | Implemented but not physically verified. |
| Hardware Verified | Successfully tested on physical hardware by the project owner. |

All 12 modules in the [preliminary inventory](PROJECT.md#preliminary-hardware-inventory)
start as **Planned**. The inventory represents the owner's collection, not verified
electrical compatibility or verified functionality.

Never claim physical verification from simulations, mocks, compilation or automated
tests. Record these as software evidence only. Keep community-reported compatibility
separate from verification performed by the project owner; a community report does
not automatically promote project support to Hardware Verified.

Physical verification records must identify the module and board revisions,
software/OS versions, connection and power setup, test scope, date, tester and
limitations. Claims apply only to the tested configuration and behaviors, not to
all revisions, interfaces or possible operating conditions.
