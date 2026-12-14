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
