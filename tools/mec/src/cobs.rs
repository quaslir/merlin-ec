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
    let mut code = 0;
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
