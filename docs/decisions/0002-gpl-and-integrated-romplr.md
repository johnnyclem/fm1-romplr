# ADR 0002: GPL-3.0-only integrated ROMPLR first release

- Status: Accepted
- Date: 2026-11-28

## Context
The product decision is to ship ROMPLR as the first release, with Neon-Link included rather than shipping a Link-only proof of concept. The fm1-base Ableton Link component is GPL-3.0-only.

## Decision
Distribute the firmware as GPL-3.0-only. The first product target is one integrated ROMPLR instrument with native Link synchronization.

## Consequences
- Firmware code and build artifacts must comply with GPL-3.0-only and preserve third-party component licenses.
- ROMPLR sample assets need explicit redistribution rights; GPL licensing of code does not automatically license samples.
- Keep Link and platform APIs behind adapters so later platform changes do not contaminate the instrument engine.
- A Link-only image may be used internally as a bring-up test, but it is not the first public product release.
