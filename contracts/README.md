# Shared contracts

The C++ core owns domain decisions and authorization. Python adapters normalize
platform events and execute authorized delivery jobs; they never access the
operational database directly. Web and desktop clients use the core API.

OKO-F07 will add versioned OpenAPI and event schemas here after F05/F06 define
storage and durable processing. This directory does not yet define a wire
protocol. A schema change requires producer and consumer tests. No credentials,
real employee data, or platform-specific domain rules belong in these contracts.
