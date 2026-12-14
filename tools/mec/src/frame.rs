use crc::CRC_32_ISO_HDLC;
pub const SOF_REQ: u8 = 0x5A;
pub const SOF_RESP: u8 = 0xA5;
pub const VERSION: u8 = 1;
pub const HDR_SIZE: usize = 8;
pub const CRC_SIZE: usize = 4;
pub const FRAME_MAX: usize = 256;
pub const PAYLOAD_MAX: usize = 244;

const CRC32: crc::Crc<u32> = crc::Crc::<u32>::new(&CRC_32_ISO_HDLC);

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Frame {
    pub sof: u8,
    pub ver: u8,
    pub cmd: u8,
    pub seq: u8,
    pub status: u8,
    pub flags: u8,
    pub payload: Vec<u8>,
}
#[derive(Debug, PartialEq, Eq)]
pub enum FrameError {
    TooShort,
    BadSof,
    BadVersion,
    BadLen,
    BadCrc,
    PayloadTooLong,
}

impl Frame {
    pub fn encode(&self) -> Result<Vec<u8>, FrameError> {
        if self.payload.len() > PAYLOAD_MAX {
            return Err(FrameError::PayloadTooLong);
        }
        let mut out = Vec::with_capacity(HDR_SIZE + self.payload.len() + CRC_SIZE);
        let header: [u8; 6] = [
            self.sof,
            self.ver,
            self.cmd,
            self.seq,
            self.status,
            self.flags,
        ];
        out.extend_from_slice(&header);
        out.extend_from_slice(&u16::to_le_bytes(self.payload.len() as u16));
        out.extend_from_slice(&self.payload);
        let crc = CRC32.checksum(&out);
        out.extend_from_slice(&crc.to_le_bytes());

        Ok(out)
    }
}

pub fn decode(raw: &[u8], expected_sof: u8) -> Result<Frame, FrameError> {
    if raw.len() < HDR_SIZE + CRC_SIZE {
        return Err(FrameError::TooShort);
    }

    if expected_sof != raw[0] {
        return Err(FrameError::BadSof);
    }

    if raw[1] != VERSION {
        return Err(FrameError::BadVersion);
    }
    let len_raw: [u8; 2] = [raw[6], raw[7]];
    let len = u16::from_le_bytes(len_raw) as usize;
    if len > PAYLOAD_MAX {
        return Err(FrameError::BadLen);
    }
    if raw.len() < (HDR_SIZE + CRC_SIZE + len) {
        return Err(FrameError::TooShort);
    }

    let crc = u32::from_le_bytes(raw[HDR_SIZE + len..HDR_SIZE + len + 4].try_into().unwrap());

    if crc != CRC32.checksum(&raw[..HDR_SIZE + len]) {
        return Err(FrameError::BadCrc);
    }
    Ok(Frame {
        sof: raw[0],
        ver: raw[1],
        cmd: raw[2],
        seq: raw[3],
        status: raw[4],
        flags: raw[5],
        payload: raw[HDR_SIZE..HDR_SIZE + len].to_vec(),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    // -----------------------------------------------------------------------
    // Test vectors from protocol.md §15 (same as firmware/tests/test_frame.c)
    // -----------------------------------------------------------------------

    struct Vector {
        name: &'static str,
        sof: u8,
        cmd: u8,
        seq: u8,
        status: u8,
        flags: u8,
        payload: &'static [u8],
        bytes: &'static [u8], // the complete frame on the wire
    }

    const VECTORS: &[Vector] = &[
        Vector {
            name: "1 GET_VERSION request",
            sof: 0x5A,
            cmd: 0x01,
            seq: 1,
            status: 0x00,
            flags: 0x00,
            payload: &[],
            bytes: &[
                0x5A, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0xC6, 0xC1, 0x8F, 0xF1,
            ],
        },
        Vector {
            name: "2 IDLE placeholder",
            sof: 0xA5,
            cmd: 0x00,
            seq: 0,
            status: 0x02,
            flags: 0x03,
            payload: &[],
            bytes: &[
                0xA5, 0x01, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0xE7, 0x4B, 0xB7, 0x89,
            ],
        },
        Vector {
            name: "3 GPIO_SET request",
            sof: 0x5A,
            cmd: 0x13,
            seq: 2,
            status: 0x00,
            flags: 0x00,
            payload: &[1, 0, 0, 0, 1, 0, 0, 0],
            bytes: &[
                0x5A, 0x01, 0x13, 0x02, 0x00, 0x00, 0x08, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00,
                0x00, 0x00, 0x06, 0x69, 0xE4, 0x74,
            ],
        },
        Vector {
            name: "4 IN_PROGRESS placeholder",
            sof: 0xA5,
            cmd: 0x13,
            seq: 2,
            status: 0x01,
            flags: 0x00,
            payload: &[],
            bytes: &[
                0xA5, 0x01, 0x13, 0x02, 0x01, 0x00, 0x00, 0x00, 0x05, 0x79, 0xC6, 0x66,
            ],
        },
        Vector {
            name: "5 GPIO_SET response OK",
            sof: 0xA5,
            cmd: 0x13,
            seq: 2,
            status: 0x00,
            flags: 0x00,
            payload: &[],
            bytes: &[
                0xA5, 0x01, 0x13, 0x02, 0x00, 0x00, 0x00, 0x00, 0x60, 0x1E, 0x7A, 0xDE,
            ],
        },
        Vector {
            name: "6 IRQ_ACK request",
            sof: 0x5A,
            cmd: 0x21,
            seq: 3,
            status: 0x00,
            flags: 0x00,
            payload: &[2, 0, 0, 0, 2, 0, 0, 0],
            bytes: &[
                0x5A, 0x01, 0x21, 0x03, 0x00, 0x00, 0x08, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00,
                0x00, 0x00, 0x97, 0x98, 0xF0, 0x7F,
            ],
        },
    ];

    /// The vector that §15 asks us to bit-flip.
    fn gpio_set() -> &'static Vector {
        &VECTORS[2]
    }

    // -----------------------------------------------------------------------
    // Helpers
    // -----------------------------------------------------------------------

    impl Vector {
        fn frame(&self) -> Frame {
            Frame {
                sof: self.sof,
                ver: VERSION,
                cmd: self.cmd,
                seq: self.seq,
                status: self.status,
                flags: self.flags,
                payload: self.payload.to_vec(),
            }
        }
    }

    /// Builds a frame by hand, following §5.1 byte by byte, independently of
    /// `Frame::encode`. Any ver and len are allowed (so we can make invalid
    /// frames); the CRC is always made valid.
    #[allow(clippy::too_many_arguments)]
    fn build_frame(
        sof: u8,
        ver: u8,
        cmd: u8,
        seq: u8,
        status: u8,
        flags: u8,
        len: u16,
        payload: &[u8],
    ) -> Vec<u8> {
        let mut out = vec![
            sof,
            ver,
            cmd,
            seq,
            status,
            flags,
            len as u8,
            (len >> 8) as u8,
        ];
        out.extend_from_slice(payload);
        let crc = CRC32.checksum(&out);
        out.extend_from_slice(&[
            crc as u8,
            (crc >> 8) as u8,
            (crc >> 16) as u8,
            (crc >> 24) as u8,
        ]);
        out
    }

    /// Small deterministic PRNG (xorshift32), so failures are reproducible.
    struct Rng(u32);
    impl Rng {
        fn next(&mut self) -> u32 {
            let mut x = self.0;
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            self.0 = x;
            x
        }
        fn byte(&mut self) -> u8 {
            self.next() as u8
        }
    }

    // -----------------------------------------------------------------------
    // Constants (§5.1)
    // -----------------------------------------------------------------------

    #[test]
    fn constants_match_spec() {
        assert_eq!(SOF_REQ, 0x5A);
        assert_eq!(SOF_RESP, 0xA5);
        assert_eq!(VERSION, 1);
        assert_eq!(HDR_SIZE, 8);
        assert_eq!(CRC_SIZE, 4);
        assert_eq!(FRAME_MAX, 256);
        assert_eq!(PAYLOAD_MAX, 244);
        assert_eq!(HDR_SIZE + PAYLOAD_MAX + CRC_SIZE, FRAME_MAX);
    }

    #[test]
    fn crc_is_crc32_iso_hdlc() {
        // The standard CRC-32 check value.
        assert_eq!(CRC32.checksum(b"123456789"), 0xCBF4_3926);
    }

    // -----------------------------------------------------------------------
    // Encode
    // -----------------------------------------------------------------------

    #[test]
    fn encode_spec_vectors() {
        for v in VECTORS {
            assert_eq!(v.frame().encode().as_deref(), Ok(v.bytes), "{}", v.name);
        }
    }

    #[test]
    fn encode_size_is_header_plus_payload_plus_crc() {
        for len in 0..=PAYLOAD_MAX {
            let mut f = VECTORS[0].frame();
            f.payload = vec![0x42; len];
            assert_eq!(
                f.encode().unwrap().len(),
                HDR_SIZE + len + CRC_SIZE,
                "len {len}"
            );
        }
    }

    #[test]
    fn encode_max_payload() {
        // A full 244-byte payload gives a 256-byte frame that matches the
        // hand-built one.
        let payload: Vec<u8> = (0..PAYLOAD_MAX).map(|i| i as u8).collect();
        let f = Frame {
            sof: SOF_REQ,
            ver: VERSION,
            cmd: 0x42,
            seq: 7,
            status: 0,
            flags: 0,
            payload: payload.clone(),
        };
        let want = build_frame(SOF_REQ, 1, 0x42, 7, 0, 0, PAYLOAD_MAX as u16, &payload);

        let got = f.encode().unwrap();
        assert_eq!(got.len(), FRAME_MAX);
        assert_eq!(got, want);
    }

    #[test]
    fn encode_rejects_payload_over_max() {
        // 245 is one byte too many.
        let mut f = VECTORS[0].frame();
        f.payload = vec![0; PAYLOAD_MAX + 1];
        assert_eq!(f.encode(), Err(FrameError::PayloadTooLong));

        f.payload = vec![0; 1000];
        assert_eq!(f.encode(), Err(FrameError::PayloadTooLong));
    }

    #[test]
    fn encode_len_is_little_endian() {
        // len 244 -> F4 00 at bytes 6..8.
        let mut f = VECTORS[0].frame();
        f.payload = vec![0; 244];
        let out = f.encode().unwrap();
        assert_eq!(&out[6..8], &[0xF4, 0x00]);
    }

    // -----------------------------------------------------------------------
    // Decode: valid frames
    // -----------------------------------------------------------------------

    #[test]
    fn decode_spec_vectors() {
        for v in VECTORS {
            assert_eq!(decode(v.bytes, v.sof), Ok(v.frame()), "{}", v.name);
        }
    }

    #[test]
    fn decode_ignores_padding() {
        // Zero padding after the CRC is allowed (§5.1) and is not part of the CRC.
        let v = gpio_set();
        let mut buf = v.bytes.to_vec();
        buf.resize(FRAME_MAX, 0);
        assert_eq!(decode(&buf, SOF_REQ), Ok(v.frame()));
    }

    #[test]
    fn decode_len_is_little_endian() {
        // Bytes F4 00 mean 244.
        let payload = [0u8; PAYLOAD_MAX];
        let buf = build_frame(SOF_REQ, 1, 0x01, 0, 0, 0, 244, &payload);
        assert_eq!(&buf[6..8], &[0xF4, 0x00]);
        assert_eq!(decode(&buf, SOF_REQ).unwrap().payload.len(), 244);
    }

    // -----------------------------------------------------------------------
    // Decode: each validation rule of §5.3
    // -----------------------------------------------------------------------

    #[test]
    fn decode_rejects_wrong_sof() {
        // A request read where a response is expected (loopback) and vice versa.
        assert_eq!(decode(VECTORS[0].bytes, SOF_RESP), Err(FrameError::BadSof));
        assert_eq!(decode(VECTORS[1].bytes, SOF_REQ), Err(FrameError::BadSof));

        // Stuck line: all 0x00 or all 0xFF.
        assert_eq!(decode(&[0x00; 12], SOF_RESP), Err(FrameError::BadSof));
        assert_eq!(decode(&[0xFF; 12], SOF_RESP), Err(FrameError::BadSof));
    }

    #[test]
    fn decode_rejects_wrong_version() {
        // The CRC is valid, so only ver is wrong.
        for ver in [0, 2, 0xFF] {
            let buf = build_frame(SOF_REQ, ver, 0x01, 1, 0, 0, 0, &[]);
            assert_eq!(
                decode(&buf, SOF_REQ),
                Err(FrameError::BadVersion),
                "ver {ver}"
            );
        }
    }

    #[test]
    fn decode_rejects_len_over_max() {
        // §15: "len = 245 must give BAD_FRAME".
        let payload = [0u8; PAYLOAD_MAX + 1];
        let buf = build_frame(SOF_REQ, 1, 0x01, 1, 0, 0, 245, &payload);
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadLen));

        // Largest possible len field.
        let mut buf = build_frame(SOF_REQ, 1, 0x01, 1, 0, 0, 0, &[]);
        buf[6] = 0xFF;
        buf[7] = 0xFF;
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadLen));
    }

    #[test]
    fn decode_rejects_every_truncation() {
        // §15: "truncation at every length must be rejected".
        let v = gpio_set();
        for n in 0..v.bytes.len() {
            assert_eq!(
                decode(&v.bytes[..n], SOF_REQ),
                Err(FrameError::TooShort),
                "n {n}"
            );
        }
    }

    #[test]
    fn decode_rejects_every_bit_flip() {
        // §15: "every single-bit flip of vector 3 must be rejected".
        let mut buf = gpio_set().bytes.to_vec();
        for bit in 0..buf.len() * 8 {
            buf[bit / 8] ^= 1 << (bit % 8);
            assert!(decode(&buf, SOF_REQ).is_err(), "bit flip {bit} accepted");
            buf[bit / 8] ^= 1 << (bit % 8); // undo
        }
    }

    #[test]
    fn decode_payload_or_crc_flip_is_crc_error() {
        // A flip outside the checked header fields is a CRC error.
        let mut buf = gpio_set().bytes.to_vec();
        buf[10] ^= 0x01; // payload byte
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadCrc));

        let mut buf = gpio_set().bytes.to_vec();
        buf[19] ^= 0x80; // last CRC byte
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadCrc));

        // Header fields that are not validated (cmd, seq, status, flags) are
        // still covered by the CRC.
        for i in 2..6 {
            let mut buf = gpio_set().bytes.to_vec();
            buf[i] ^= 0x01;
            assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadCrc), "byte {i}");
        }
    }

    #[test]
    fn decode_rejects_big_endian_crc() {
        // The CRC is stored little-endian (§6): the same value big-endian is wrong.
        let mut buf = VECTORS[0].bytes.to_vec();
        buf[8..12].reverse();
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadCrc));
    }

    #[test]
    fn decode_validation_order() {
        // Rules are checked in order (§5.3): the first broken rule is reported.

        // Wrong sof AND wrong ver -> sof.
        let buf = build_frame(SOF_RESP, 9, 0x01, 1, 0, 0, 0, &[]);
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadSof));

        // Wrong ver AND len too big AND short -> ver.
        let mut buf = build_frame(SOF_REQ, 9, 0x01, 1, 0, 0, 0, &[]);
        buf[6] = 0xFF;
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadVersion));

        // len too big AND short -> len (not short).
        let mut buf = build_frame(SOF_REQ, 1, 0x01, 1, 0, 0, 0, &[]);
        buf[6] = 0xFF;
        assert_eq!(decode(&buf, SOF_REQ), Err(FrameError::BadLen));

        // Short AND (therefore) bad CRC -> short.
        assert_eq!(
            decode(&gpio_set().bytes[..19], SOF_REQ),
            Err(FrameError::TooShort)
        );
    }

    #[test]
    fn decode_never_panics_on_random_garbage() {
        let mut rng = Rng(0x1234_5678);
        for _ in 0..20_000 {
            let len = (rng.next() % 300) as usize;
            let mut garbage: Vec<u8> = (0..len).map(|_| rng.byte()).collect();
            // Make the header plausible half the time, so the later checks
            // get exercised too.
            if len >= HDR_SIZE && rng.next() & 1 == 0 {
                garbage[0] = SOF_REQ;
                garbage[1] = VERSION;
                garbage[7] = 0;
            }
            if let Ok(f) = decode(&garbage, SOF_REQ) {
                assert!(HDR_SIZE + f.payload.len() + CRC_SIZE <= garbage.len());
            }
        }
    }

    // -----------------------------------------------------------------------
    // Round trip
    // -----------------------------------------------------------------------

    #[test]
    fn roundtrip_random_frames() {
        // Encode must match the hand-built bytes, and decode must give back
        // the same fields.
        let mut rng = Rng(0xC0FF_EE01);
        for _ in 0..1000 {
            let len = (rng.next() as usize) % (PAYLOAD_MAX + 1);
            let f = Frame {
                sof: if rng.next() & 1 == 1 {
                    SOF_REQ
                } else {
                    SOF_RESP
                },
                ver: VERSION,
                cmd: rng.byte(),
                seq: rng.byte(),
                status: rng.byte(),
                flags: rng.byte(),
                payload: (0..len).map(|_| rng.byte()).collect(),
            };
            let want = build_frame(
                f.sof, 1, f.cmd, f.seq, f.status, f.flags, len as u16, &f.payload,
            );

            let wire = f.encode().unwrap();
            assert_eq!(wire, want);
            assert_eq!(decode(&wire, f.sof), Ok(f));
        }
    }
}
