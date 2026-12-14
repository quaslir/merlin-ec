#[derive(Debug, PartialEq, Eq)]

pub enum CobsError {
    Zero,
    Trunc,
}

fn reopen_block(out: &mut Vec<u8>, code: &mut u8, code_idx: &mut usize) {
    out[*code_idx] = *code;
    *code_idx = out.len();
    out.push(0x0);
    *code = 1;
}

/// Worst-case COBS encoded length of `n` raw bytes, without the trailing
/// 0x00 delimiter. Mirrors `MEC_COBS_MAX_ENC` in the firmware.
pub const fn max_encoded_len(n: usize) -> usize {
    n + n / 254 + 1
}

pub fn encode(input: &[u8]) -> Vec<u8> {
    let mut out = Vec::with_capacity(input.len() + input.len() / 254 + 2);
    let mut code_idx: usize = 0;
    let mut code: u8 = 1;

    out.push(0x0);

    for (i, &b) in input.iter().enumerate() {
        if b == 0 {
            reopen_block(&mut out, &mut code, &mut code_idx);
        } else {
            out.push(b);
            code += 1;
            if code == 0xFF && i + 1 < input.len() {
                reopen_block(&mut out, &mut code, &mut code_idx);
            }
        }
    }
    out[code_idx] = code;
    out
}

pub fn decode(input: &[u8]) -> Result<Vec<u8>, CobsError> {
    let mut out = Vec::with_capacity(input.len());
    let mut i = 0;
    let mut code;
    while i < input.len() {
        code = input[i];
        i += 1;

        if code == 0 {
            return Err(CobsError::Zero);
        }
        let len = (code - 1) as usize;

        if i + len > input.len() {
            return Err(CobsError::Trunc);
        }
        let block = &input[i..i + len];
        if block.contains(&0) {
            return Err(CobsError::Zero);
        } else {
            out.extend_from_slice(block);
            i += len;
        }

        if code < 0xFF && i < input.len() {
            out.push(0);
        }
    }

    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    // -----------------------------------------------------------------------
    // Helpers
    // -----------------------------------------------------------------------

    /// Checks one example in both directions:
    /// `raw` must encode to exactly `encoded`, and `encoded` must decode back to `raw`.
    fn check(raw: &[u8], encoded: &[u8]) {
        assert_eq!(encode(raw), encoded, "encode({raw:02X?})");
        assert_eq!(decode(encoded), Ok(raw.to_vec()), "decode({encoded:02X?})");
    }

    /// The bytes `from..=to`, e.g. `range(1, 3)` is `[1, 2, 3]`.
    fn range(from: u8, to: u8) -> Vec<u8> {
        (from..=to).collect()
    }

    /// Glues byte slices together, so expected outputs read left to right.
    fn cat(parts: &[&[u8]]) -> Vec<u8> {
        parts.concat()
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
    // Small examples (the classic ones from the COBS paper / Wikipedia)
    // -----------------------------------------------------------------------

    #[test]
    fn empty_input_is_a_single_code_byte() {
        check(&[], &[0x01]);
    }

    #[test]
    fn one_nonzero_byte() {
        check(&[0x11], &[0x02, 0x11]);
    }

    #[test]
    fn single_zero() {
        check(&[0x00], &[0x01, 0x01]);
    }

    #[test]
    fn two_zeros() {
        check(&[0x00, 0x00], &[0x01, 0x01, 0x01]);
    }

    #[test]
    fn zero_on_both_sides() {
        check(&[0x00, 0x11, 0x00], &[0x01, 0x02, 0x11, 0x01]);
    }

    #[test]
    fn zero_in_the_middle() {
        check(&[0x11, 0x22, 0x00, 0x33], &[0x03, 0x11, 0x22, 0x02, 0x33]);
    }

    #[test]
    fn no_zeros_at_all() {
        check(&[0x11, 0x22, 0x33, 0x44], &[0x05, 0x11, 0x22, 0x33, 0x44]);
    }

    #[test]
    fn trailing_zeros() {
        check(&[0x11, 0x00, 0x00, 0x00], &[0x02, 0x11, 0x01, 0x01, 0x01]);
    }

    #[test]
    fn all_zeros() {
        // n zeros -> n + 1 bytes of 0x01.
        for n in 0..10 {
            check(&vec![0x00; n], &vec![0x01; n + 1]);
        }
    }

    // -----------------------------------------------------------------------
    // The 254-byte block limit: a code byte can describe at most 254 data
    // bytes (code 0xFF), after which a new block must start.
    // -----------------------------------------------------------------------

    #[test]
    fn exactly_254_nonzero_bytes_fit_in_one_block() {
        // 01..FE -> FF 01..FE  (no extra code byte at the end)
        check(&range(0x01, 0xFE), &cat(&[&[0xFF], &range(0x01, 0xFE)]));
    }

    #[test]
    fn leading_zero_then_254_nonzero_bytes() {
        // 00 01..FE -> 01 FF 01..FE
        check(
            &cat(&[&[0x00], &range(0x01, 0xFE)]),
            &cat(&[&[0x01, 0xFF], &range(0x01, 0xFE)]),
        );
    }

    #[test]
    fn nonzero_255_bytes_need_a_second_block() {
        // 01..FF -> FF 01..FE 02 FF
        check(
            &range(0x01, 0xFF),
            &cat(&[&[0xFF], &range(0x01, 0xFE), &[0x02, 0xFF]]),
        );
    }

    #[test]
    fn full_block_followed_by_a_zero() {
        // 02..FF 00 -> FF 02..FF 01 01
        check(
            &cat(&[&range(0x02, 0xFF), &[0x00]]),
            &cat(&[&[0xFF], &range(0x02, 0xFF), &[0x01, 0x01]]),
        );
    }

    #[test]
    fn almost_full_block_then_zero_then_byte() {
        // 03..FF 00 01 -> FE 03..FF 02 01
        check(
            &cat(&[&range(0x03, 0xFF), &[0x00, 0x01]]),
            &cat(&[&[0xFE], &range(0x03, 0xFF), &[0x02, 0x01]]),
        );
    }

    #[test]
    fn many_full_blocks_in_a_row() {
        // 3 * 254 nonzero bytes -> three FF blocks, no trailing code byte.
        let raw = vec![0xAA; 3 * 254];
        let block = cat(&[&[0xFF], &[0xAA; 254]]);
        check(&raw, &cat(&[&block, &block, &block]));
    }

    // -----------------------------------------------------------------------
    // A real frame from protocol.md §15 (same vector as firmware/tests/test_cobs.c)
    // -----------------------------------------------------------------------

    #[test]
    fn get_version_request_frame() {
        let frame = [
            0x5A, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0xC6, 0xC1, 0x8F, 0xF1,
        ];
        let wire = [
            0x05, 0x5A, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x05, 0xC6, 0xC1, 0x8F, 0xF1,
        ];
        check(&frame, &wire);
    }

    // -----------------------------------------------------------------------
    // Properties that must hold for every input
    // -----------------------------------------------------------------------

    /// Inputs that stress the block boundaries: every length from 0 to 1100,
    /// filled with several patterns (no zeros, all zeros, zero every k bytes,
    /// random bytes).
    fn interesting_inputs() -> Vec<Vec<u8>> {
        let mut rng = Rng(0xC0FF_EE01);
        let mut inputs = Vec::new();
        for len in 0..=1100 {
            inputs.push(vec![0x42; len]);
            inputs.push(vec![0x00; len]);
            for k in [2, 3, 254, 255, 256] {
                inputs.push(
                    (0..len)
                        .map(|i| if i % k == k - 1 { 0 } else { 0x42 })
                        .collect(),
                );
            }
            inputs.push((0..len).map(|_| rng.byte()).collect());
        }
        inputs
    }

    #[test]
    fn decode_undoes_encode() {
        for raw in interesting_inputs() {
            assert_eq!(decode(&encode(&raw)), Ok(raw.clone()), "len {}", raw.len());
        }
    }

    #[test]
    fn encoded_output_never_contains_zero() {
        // That is the whole point of COBS: 0x00 is free to use as a frame delimiter.
        for raw in interesting_inputs() {
            assert!(!encode(&raw).contains(&0), "len {}", raw.len());
        }
    }

    #[test]
    fn encoded_size_is_within_bounds() {
        // Overhead is at least 1 byte and at most 1 byte per started 254 bytes.
        for raw in interesting_inputs() {
            let n = raw.len();
            let got = encode(&raw).len();
            let max = max_encoded_len(n);
            assert!(got > n && got <= max, "len {n}: encoded {got}, max {max}");
        }
    }

    #[test]
    fn encode_has_exactly_one_byte_overhead_when_input_has_zeros_spaced_closely() {
        // When no run of nonzero bytes reaches 254, the code bytes simply
        // replace the zeros, plus one leading code byte.
        for raw in interesting_inputs() {
            let longest_run = raw.split(|&b| b == 0).map(<[u8]>::len).max().unwrap_or(0);
            if longest_run < 254 {
                assert_eq!(encode(&raw).len(), raw.len() + 1, "len {}", raw.len());
            }
        }
    }

    // -----------------------------------------------------------------------
    // Decoding malformed input
    // -----------------------------------------------------------------------

    #[test]
    fn decode_empty_gives_empty() {
        assert_eq!(decode(&[]), Ok(vec![]));
    }

    #[test]
    fn decode_rejects_zero_code_byte() {
        assert_eq!(decode(&[0x00]), Err(CobsError::Zero));
        assert_eq!(decode(&[0x00, 0x11]), Err(CobsError::Zero));
    }

    #[test]
    fn decode_rejects_zero_code_byte_after_a_valid_block() {
        // 02 11 is fine, then the next code byte is 0.
        assert_eq!(decode(&[0x02, 0x11, 0x00]), Err(CobsError::Zero));
    }

    #[test]
    fn decode_rejects_zero_inside_a_block() {
        // Code 03 says "2 data bytes follow", but one of them is 0.
        assert_eq!(decode(&[0x03, 0x11, 0x00]), Err(CobsError::Zero));
        assert_eq!(decode(&[0x03, 0x00, 0x11]), Err(CobsError::Zero));
    }

    #[test]
    fn decode_rejects_block_longer_than_input() {
        // Code 05 promises 4 data bytes, only 2 are there.
        assert_eq!(decode(&[0x05, 0x11, 0x22]), Err(CobsError::Trunc));
        // Code byte alone with nothing after it.
        assert_eq!(decode(&[0x02]), Err(CobsError::Trunc));
        assert_eq!(decode(&[0xFF]), Err(CobsError::Trunc));
        // Valid first block, truncated second block.
        assert_eq!(decode(&[0x02, 0x11, 0x03, 0x22]), Err(CobsError::Trunc));
    }

    #[test]
    fn decode_rejects_every_truncation_of_a_valid_encoding() {
        // Cutting a valid encoding short in the middle of a block must be
        // caught. (Cutting exactly at a block boundary is still valid COBS
        // of a shorter message, so only mid-block cuts are checked.)
        let encoded = encode(&[0x11, 0x22, 0x33, 0x00, 0x44, 0x55]);
        // encoded = 04 11 22 33 03 44 55; block boundaries at 0, 4, 7.
        assert_eq!(encoded, [0x04, 0x11, 0x22, 0x33, 0x03, 0x44, 0x55]);
        for cut in [1, 2, 3, 5, 6] {
            assert_eq!(
                decode(&encoded[..cut]),
                Err(CobsError::Trunc),
                "cut at {cut}"
            );
        }
    }

    #[test]
    fn decode_never_panics_on_random_garbage() {
        let mut rng = Rng(0x1234_5678);
        for _ in 0..20_000 {
            let len = (rng.next() % 600) as usize;
            let garbage: Vec<u8> = (0..len).map(|_| rng.byte()).collect();
            // Any result is fine, as long as it doesn't panic, and a
            // successful decode can never be longer than its input.
            if let Ok(out) = decode(&garbage) {
                assert!(out.len() <= garbage.len());
            }
        }
    }
}
