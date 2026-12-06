//============================================================================
// Copyright (C) 2026 Sunny Matato
//
// This program is free software. It comes without any warranty, to
// the extent permitted by applicable law. You can redistribute it
// and/or modify it under the terms of the Do What The Fuck You Want
// To Public License, Version 2, as published by Sam Hocevar.
// See http://www.wtfpl.net/ for more details.
//============================================================================
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "hdlc_decoder.h"
#include "hdlc_encoder.h"
#include "hdlc_test_router.h"
#include "hdlc_test_frame.h"
#include "hdlc_test_sink.h"
#include "hdlc_test_carrier.h"

typedef struct {
    uint8_t frame[3U + UINT8_MAX];
    size_t size;
    unsigned count;
} Capture;

static HdlcDecoder rx;
static Capture captured;
static bool ready;
static HdlcTestFrameSource source;

static void capture_(HdlcDecoderFrame *frame) {
    size_t size = 3U + frame->raw[2];
    memcpy(captured.frame, frame->raw, size);
    captured.size = size;
    ++captured.count;
}

static void routeByte_(uint8_t byte) {
    HdlcTest_input_(&rx, byte);
}

static void notify_(HdlcEncoderStatus status) {
    ready = status == HDLC_ENCODER_READY;
}

static HdlcDecoderFrame *acquire_(void) {
    return HdlcTest_acquireFrame_(&source);
}

int main(void) {
    HdlcEncoder tx;
    HdlcDecoder_ctor(&rx, &HdlcFraming_defaultVtbl,
                     &acquire_,
                     &capture_);
    HdlcEncoder_ctor(&tx, &HdlcFraming_defaultVtbl,
                     &notify_);
    uint8_t payload[UINT8_MAX];
    uint8_t frame[4U + UINT8_MAX];
    HdlcEncoderSink_Frame sink = {
        frame, &routeByte_, &HdlcTest_gc_,
    };
    uint8_t seq = 0U;
    for (unsigned length = 0U; length <= UINT8_MAX; ++length) {
        for (unsigned seed = 0U; seed <= UINT8_MAX; ++seed) {
            for (size_t i = 0U; i < length; ++i) {
                payload[i] = (uint8_t)(seed + i);
            }
            size_t size = HdlcTest_buildFrame_(
                frame, seq, (uint8_t)seed, payload, length);
            unsigned count = captured.count;
            HdlcEncoder_init(&tx, &sink);
            while (!ready) {
                HdlcEncoder_dispatch(&tx);
            }
            if (captured.count != count + 1U
                || captured.size != length + 3U
                || captured.frame[0] != seq
                || captured.frame[1] != (uint8_t)seed
                || captured.frame[2] != length
                || memcmp(captured.frame, frame, size - 1U) != 0
                || memcmp(&captured.frame[3], payload, length) != 0)
            {
                fprintf(stderr, "length=%u seed=%u\n", length, seed);
                return 1;
            }
            ++seq;
            if (tx.frame != NULL) {
                return 1;
            }
        }
    }
    return 0;
}
