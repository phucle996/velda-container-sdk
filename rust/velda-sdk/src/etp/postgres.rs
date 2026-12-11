use crate::etp::{
    DEFAULT_OUT_CAP, EtpClient, EtpError, VERB_EXEC, VERB_QUERY, call_etp, check_status,
};

#[derive(Debug, Clone, Copy)]
pub struct Postgres {
    binding_idx: u16,
    out_cap: usize,
}

impl EtpClient for Postgres {
    const KIND: &'static str = "postgres";

    #[inline]
    fn from_binding_idx(binding_idx: u16) -> Self {
        Self {
            binding_idx,
            out_cap: DEFAULT_OUT_CAP,
        }
    }
}

impl Postgres {
    #[inline]
    pub fn with_response_cap(mut self, bytes: usize) -> Self {
        self.out_cap = bytes.max(256);
        self
    }

    pub fn query_rows(&self, sql: &str, params: &[&dyn ToSql]) -> Result<Vec<Row>, EtpError> {
        let encoded: Vec<String> = params.iter().map(|p| p.to_sql_text()).collect();
        let meta: Vec<(&[u8], &[u8])> = encoded
            .iter()
            .map(|v| (b"p".as_slice(), v.as_bytes()))
            .collect();
        let resp = call_etp(
            self.binding_idx,
            VERB_QUERY,
            0,
            sql.as_bytes(),
            &meta,
            &[],
            self.out_cap,
        )?;
        check_status(&resp)?;
        parse_rows(&resp.body)
    }

    pub fn query_all<T: FromRow>(
        &self,
        sql: &str,
        params: &[&dyn ToSql],
    ) -> Result<Vec<T>, EtpError> {
        let rows = self.query_rows(sql, params)?;
        let mut out = Vec::with_capacity(rows.len());
        for row in &rows {
            out.push(T::from_row(row)?);
        }
        Ok(out)
    }

    pub fn query_one<T: FromRow>(
        &self,
        sql: &str,
        params: &[&dyn ToSql],
    ) -> Result<Option<T>, EtpError> {
        let rows = self.query_rows(sql, params)?;
        match rows.first() {
            Some(row) => Ok(Some(T::from_row(row)?)),
            None => Ok(None),
        }
    }

    pub fn exec(&self, sql: &str, params: &[&dyn ToSql]) -> Result<u64, EtpError> {
        let encoded: Vec<String> = params.iter().map(|p| p.to_sql_text()).collect();
        let meta: Vec<(&[u8], &[u8])> = encoded
            .iter()
            .map(|v| (b"p".as_slice(), v.as_bytes()))
            .collect();
        let resp = call_etp(
            self.binding_idx,
            VERB_EXEC,
            0,
            sql.as_bytes(),
            &meta,
            &[],
            self.out_cap,
        )?;
        check_status(&resp)?;
        Ok(resp
            .meta_str("tag")
            .and_then(|tag| tag.split_whitespace().last())
            .and_then(|n| n.parse::<u64>().ok())
            .unwrap_or(0))
    }
}

#[derive(Debug, Clone)]
pub struct Row {
    cols: Vec<(String, Option<String>)>,
}

impl Row {
    pub fn get_raw(&self, col: &str) -> Option<&str> {
        self.cols
            .iter()
            .find(|(k, _)| k == col)
            .and_then(|(_, v)| v.as_deref())
    }

    pub fn get<T: FromSql>(&self, col: &str) -> Result<T, EtpError> {
        T::from_sql(self.get_raw(col), col)
    }

    pub fn columns(&self) -> &[(String, Option<String>)] {
        &self.cols
    }
}

pub trait FromRow: Sized {
    fn from_row(row: &Row) -> Result<Self, EtpError>;
}

pub trait ToSql {
    fn to_sql_text(&self) -> String;
}

impl ToSql for &str {
    fn to_sql_text(&self) -> String {
        (*self).to_string()
    }
}

impl ToSql for String {
    fn to_sql_text(&self) -> String {
        self.clone()
    }
}

impl ToSql for bool {
    fn to_sql_text(&self) -> String {
        if *self { "true".into() } else { "false".into() }
    }
}

macro_rules! impl_to_sql_display {
    ($($t:ty),* $(,)?) => {
        $(
            impl ToSql for $t {
                fn to_sql_text(&self) -> String {
                    self.to_string()
                }
            }
        )*
    };
}

impl_to_sql_display!(i16, i32, i64, u16, u32, u64, f32, f64);

pub trait FromSql: Sized {
    fn from_sql(raw: Option<&str>, col: &str) -> Result<Self, EtpError>;
}

impl<T: FromSql> FromSql for Option<T> {
    fn from_sql(raw: Option<&str>, col: &str) -> Result<Self, EtpError> {
        match raw {
            None => Ok(None),
            Some(v) => Ok(Some(T::from_sql(Some(v), col)?)),
        }
    }
}

impl FromSql for String {
    fn from_sql(raw: Option<&str>, col: &str) -> Result<Self, EtpError> {
        raw.map(ToString::to_string)
            .ok_or_else(|| EtpError::Protocol(format!("column '{col}' is null")))
    }
}

impl FromSql for bool {
    fn from_sql(raw: Option<&str>, col: &str) -> Result<Self, EtpError> {
        match raw {
            Some("t" | "true" | "1" | "TRUE") => Ok(true),
            Some("f" | "false" | "0" | "FALSE") => Ok(false),
            Some(other) => Err(EtpError::Protocol(format!(
                "column '{col}': invalid bool '{other}'"
            ))),
            None => Err(EtpError::Protocol(format!("column '{col}' is null"))),
        }
    }
}

macro_rules! impl_from_sql_parse {
    ($($t:ty),* $(,)?) => {
        $(
            impl FromSql for $t {
                fn from_sql(raw: Option<&str>, col: &str) -> Result<Self, EtpError> {
                    let s = raw.ok_or_else(|| EtpError::Protocol(format!("column '{col}' is null")))?;
                    s.parse::<$t>().map_err(|_| {
                        EtpError::Protocol(format!(
                            "column '{col}': cannot parse '{s}' as {}",
                            stringify!($t)
                        ))
                    })
                }
            }
        )*
    };
}

impl_from_sql_parse!(i16, i32, i64, u16, u32, u64, f32, f64);

fn parse_rows(body: &[u8]) -> Result<Vec<Row>, EtpError> {
    if body.is_empty() {
        return Ok(Vec::new());
    }
    let arr: Vec<serde_json::Map<String, serde_json::Value>> = serde_json::from_slice(body)
        .map_err(|e| EtpError::Protocol(format!("invalid postgres rows json: {e}")))?;
    let mut rows = Vec::with_capacity(arr.len());
    for obj in arr {
        let mut cols = Vec::with_capacity(obj.len());
        for (k, v) in obj {
            let text = match v {
                serde_json::Value::Null => None,
                serde_json::Value::String(s) => Some(s),
                other => Some(other.to_string()),
            };
            cols.push((k, text));
        }
        rows.push(Row { cols });
    }
    Ok(rows)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_pg_rows() {
        let raw = br#"[{"id":"42","name":"alice","active":"t","note":null}]"#;
        let rows = parse_rows(raw).unwrap();
        assert_eq!(rows.len(), 1);
        assert_eq!(rows[0].get::<i64>("id").unwrap(), 42);
        assert_eq!(rows[0].get::<String>("name").unwrap(), "alice");
        assert!(rows[0].get::<bool>("active").unwrap());
        assert_eq!(rows[0].get::<Option<String>>("note").unwrap(), None);
    }
}
