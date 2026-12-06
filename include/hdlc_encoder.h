//============================================================================
// Copyright (C) 2026 Sunny Matato
//
// This program is free software. It comes without any warranty, to
// the extent permitted by applicable law. You can redistribute it
// and/or modify it under the terms of the Do What The Fuck You Want
// To Public License, Version 2, as published by Sam Hocevar.
// See http://www.wtfpl.net/ for more details.
//============================================================================
#ifndef HDLC_ENCODER_H_
#define HDLC_ENCODER_H_

#include <stddef.h>
#include <stdint.h>
#include "hdlc_framing.h"

typedef enum {
    HDLC_ENCODER_BUSY,
    HDLC_ENCODER_READY,
} HdlcEncoderStatus;

typedef void (*HdlcEncoderByteSink)(uint8_t byte);

typedef void (*HdlcEncoderGcSink)(uint8_t const *raw);

typedef struct {
    uint8_t const *raw;
    HdlcEncoderByteSink emit;
    HdlcEncoderGcSink gc;
} HdlcEncoderSink_Frame;

typedef void (*HdlcEncoderSink_DoneNotify)(HdlcEncoderStatus status);

typedef struct {
    uint8_t state;
    size_t idx;
    uint8_t chksum;
    HdlcFramingVtbl const *esc;
    HdlcEncoderSink_Frame const *frame;
    HdlcEncoderSink_DoneNotify notify;
} HdlcEncoder;

void HdlcEncoder_ctor(HdlcEncoder *me,
                      HdlcFramingVtbl const *framing,
                      HdlcEncoderSink_DoneNotify notify);
void HdlcEncoder_init(HdlcEncoder *me, HdlcEncoderSink_Frame const *frame);
void HdlcEncoder_dispatch(HdlcEncoder *me);

#endif // HDLC_ENCODER_H_
