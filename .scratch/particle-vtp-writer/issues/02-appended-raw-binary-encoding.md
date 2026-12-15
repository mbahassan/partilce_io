# 02: Appended raw binary encoding (the default)

**What to build:** **Snapshots** are written by default with appended raw binary data, so files are small and fast. ASCII stays available as an option for debugging. Both `Writer<float>` and `Writer<double>` write their floating-point arrays in their own type with no conversion. See the spec's Implementation Decisions.

**Blocked by:** 01 (Tracer bullet: one Snapshot, end to end)

**Status:** done

- [x] Raw binary appended after the XML is the default encoding; ASCII is chosen explicitly
- [x] Binary output uses little-endian byte order and a `UInt64` header type
- [x] Floating-point arrays use the writer's number type (`Float32` or `Float64`); ids and indices are 64-bit integers
- [x] The test-only reader parses appended raw data as well as ASCII
- [x] The existing tests run against both encodings and both number types, with the same expected values
