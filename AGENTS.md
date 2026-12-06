# sm_hdlc

C99 HDLC framing encoder/decoder for the sm_tracer wire protocol. No heap, no OS,
no transport, no queue, no sm_hsm/SST, no UI. Instance fields are internal state:
callers must not modify them or reconstruct an instance during an operation.

Targets: `sm_hdlc_encoder` (`include/hdlc_encoder.h`, `src/hdlc_encoder.c`),
`sm_hdlc_decoder` (`include/hdlc_decoder.h`, `src/hdlc_decoder.c`),
`sm_hdlc_framing` (`include/hdlc_framing.h`, `src/hdlc_framing.c`). Framing is the
public dependency of both; encoder and decoder must not depend on each other.
`add_subdirectory` consumers get the three libraries only, no examples, no tests.

Verification must stay warning-free and fully green:

```sh
cmake -S . -B /tmp/sm-hdlc-build-debug -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-Wall -Wextra -Wpedantic -Werror"
cmake --build /tmp/sm-hdlc-build-debug
ctest --test-dir /tmp/sm-hdlc-build-debug --output-on-failure
```

## API surface

- Encoder exposes `HdlcEncoder_ctor`, `HdlcEncoder_init`, `HdlcEncoder_dispatch`
  only. Decoder exposes `HdlcDecoder_ctor`, `HdlcDecoder_dispatch` only.
- Do not add cancellation, completion queries, synchronous drive loops, standalone
  byte encoding, internal queues, buffer/DMA interfaces, implicit globals, or
  internal static state.
- The notify callback is copied into the instance at ctor. The framing table and
  the frame descriptor are borrowed and must outlive their use.
- Every callback is a closed binding: one distinct function per instance, no
  context parameter. A callback body must not serve more than one instance, and
  two instances must not share one body.
- An instance reaches its own state through file-scope or static storage. Do not
  reintroduce a `void *` context parameter, and do not assume an instance is
  embedded in a host object.
- `acquire` returns the frame supplier's carrier, `emit` hands a frame to the
  consumer; they are independent bindings and may name different owners.

## Wire format

- `0x7E Seq RecID Length Payload Checksum 0x7E`.
- Between flags, `0x7D` and `0x7E` escape as `0x7D (byte ^ 0x20)`.
- Length is one byte: payload 0..255. Zero payload is a complete frame and still
  needs a readable three-byte header.
- The unescaped sum from Seq through Checksum is `0xFF` mod 256.
- Decoder callbacks see `Seq RecID Length Payload`, never flags or checksum; valid
  bytes are `3 + raw[2]`. One frame takes at most `2 + 2 * (4 + payloadSize)`
  wire bytes, 520 at the maximum payload.

## Decoder contract

- Call `acquire` only in active entry and only when no carrier is mounted.
  Repeated or trailing flags reuse the mounted carrier.
- A successful acquire returns a non-null descriptor with non-null raw and
  `size >= 3`, where size is the writable capacity from raw.
- Keep the descriptor and storage valid with unchanged raw/size until delivery or
  reconstruction.
- Invalid checksum, interrupted frames, illegal escapes, and length over capacity
  clear progress and retain the carrier. Never release the carrier here.
- Length over capacity is a normal receive failure, not an assertion. A null
  acquire result violates the supply contract and must assert.
- On valid checksum: detach, clear progress, enter idle, then hand the descriptor
  to the frame sink and never touch it again. The sink accepts unconditionally and
  may retain, recycle, or free the carrier inside the callback.
- Do not supply retained storage again until its consumer releases it. Capacity
  stays in `frame->size`; the checksum is not stored, so a decoded frame may
  occupy the entire capacity.
- Reinitialization is a new ctor after dispatch is quiesced; the caller reclaims
  the detached carrier.
- Hold no frame array, allocator, GC interface, or cached frames.

## Encoder contract

- `init` runs only from dead, only when no frame is mounted, and accepts the
  descriptor together with its processing and reclamation lifetime.
- Keep the descriptor and raw bytes valid and immutable until GC. Allocation,
  pools, and reference counting remain application-owned.
- `raw` is `Seq RecID Length Payload` with at least `3 + raw[2]` readable bytes.
  The descriptor carries no independent size, so that capacity is a caller
  obligation. Read Seq, RecID, and Length from raw; do not copy them into the
  instance. Static carriers may pass a no-op GC, and the descriptor itself may
  live inside the allocation GC frees.
- The closing flag must not release or notify. The next dispatch must, in order:
  detach, GC exactly once, notify `HDLC_ENCODER_READY`, enter dead. Extra
  dispatches in dead produce no output, no GC, and no notification.
- Provide no cancellation path. Once accepted, a frame must be driven to
  completion before its descriptor or raw storage is reused.
- Clear the instance frame reference before GC and never access the descriptor or
  raw afterwards. Notify is instance-level and must outlive frame GC.
- GC receives only `raw`. Recover the carrier from it, for example with
  `offsetof`, or track it per instance; nothing else identifies the allocation.
- The sink must accept every emitted byte in order. No rejection, retry, or
  backpressure; advance only when a byte can be accepted.
- READY reports frame reclamation only; output buffer reuse is a separate lifetime
  from physical transmission.

## FSM implementation

- One state switch in the public dispatch, one case per state, one normal exit.
- Decoder: handle events and inherited parent transitions inside each state case.
  Do not pre-route control events, merge normal and escaped states, or add a second
  dispatch helper.
- Encoder has 14 states, decoder has 11. Do not add states or another event
  classifier.

Encoder behaviour:

- ctor mounts framing and an optional instance-level notify sink and enters dead.
  `init` clears `idx`/`chksum`, notifies BUSY, and emits no byte.
- The first dispatch emits the opening flag. Every encoding dispatch emits exactly
  one wire byte; a transformed byte needs a separate dispatch.
- Add each raw byte to the checksum exactly once, before any escape prefix, and
  never again in an escaped substate. Complement the checksum once.
- Payload progress is `idx == 3 + raw[2]`; do not introduce a remaining count.
  Zero payload skips the payload states even when the zero Length is escaped.
- `idx` is `size_t` because raw can hold 258 bytes.

Decoder behaviour:

- Trust the signal, not the byte: control signals ignore `byte`, BYTE uses it as
  data even at `0x7E`/`0x7D`. Unknown signals violate the dispatch contract.
  `tests/hdlc_test_router.h` is the classification reference.
- A flag enters active from idle and re-enters active anywhere inside it,
  selecting waitSeq. Escape enters the matching escaped substate; another escape
  returns to idle.
- Fields walk Seq, RecID, Length, Payload when nonzero, Checksum.
- A valid checksum delivers and returns to idle; an invalid one retains the carrier
  and also returns to idle. A flag must precede the next Seq; bare
  length-delimited frames are not accepted.

## Framing vtbl

- Both constructors require a non-null `HdlcFramingVtbl const *`; pass
  `&HdlcFraming_defaultVtbl` for `0x7E`/`0x7D`/XOR.
- All three entries are required, flag and escape must differ, and a transform
  result must equal neither.
- Each instance borrows its table, which must stay valid and immutable for that
  instance's lifetime. No mid-frame rebinding, no global mutable rules.
- Methods must be pure, deterministic, must not reenter or mutate the caller, and
  must not carry extra policy context or allocate.
- Transform follows the instance direction. Asymmetric rules need separate TX/RX
  tables with matching flag and escape and inverse transforms; the default XOR is
  self-inverse and may be shared.
- Only flag, escape, and byte transformation are polymorphic. Field layout, the
  one-byte additive checksum, and the decoder topology are fixed.

## Assertion port

- All assertions go through `HDLC_ASSERT` from `ports/hdlc_port.h`. CMake adds
  `ports/` privately; non-CMake builds must add it explicitly.
- Override by defining `HDLC_PORT_HEADER` to a quoted header name plus its include
  directory, or by predefining `HDLC_ASSERT`. No definition means standard C
  `assert`.
- A custom assertion must evaluate its condition once and must not return on
  failure. `NDEBUG` removes only default checks, never the caller's obligations.
- Assert only contract violations at input boundaries and on newly acquired
  carriers; recoverable input errors such as length over capacity take normal
  branches. Do not re-assert facts already established by state transitions.

## Conventions

- Serialize all operations on one instance. A callback must not dispatch, init, or
  reconstruct its own instance; it may drive a different one. Provide no internal
  locking and no runtime reentrancy guard.
- Four spaces, trailing underscore on helpers, `Object_action` public functions,
  `uint8_t const *` pointer qualifiers.
- Do not add or remove code comments unless explicitly requested.
