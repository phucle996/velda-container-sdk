use crate::etp::{EtpClient, EtpError, VERB_PUBLISH, call_etp, check_status};

#[derive(Debug, Clone, Copy)]
pub struct Nats {
    binding_idx: u16,
}

impl EtpClient for Nats {
    const KIND: &'static str = "nats";

    #[inline]
    fn from_binding_idx(binding_idx: u16) -> Self {
        Self { binding_idx }
    }
}

impl Nats {
    pub fn publish(&self, subject: &str, payload: impl AsRef<[u8]>) -> Result<(), EtpError> {
        let resp = call_etp(
            self.binding_idx,
            VERB_PUBLISH,
            0,
            subject.as_bytes(),
            &[],
            payload.as_ref(),
            256,
        )?;
        check_status(&resp)
    }
}
