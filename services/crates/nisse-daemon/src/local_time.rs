// SPDX-License-Identifier: GPL-2.0-or-later
//! Dates and times of day where the person is (N-940i). The system's own zone rules (`localtime_r`, `mktime`) are used, so summer time and a changed time zone are right.

const WEEKDAYS: [&str; 7] = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"];

fn local(ms: u64) -> libc::tm {
    let secs = (ms / 1000) as libc::time_t;
    // SAFETY: both pointers are to values on this stack; a tm of zeros is a valid one.
    unsafe {
        let mut out: libc::tm = std::mem::zeroed();
        libc::localtime_r(&secs, &mut out);
        out
    }
}

/// The person's date at a moment, `2026-12-28`.
pub fn date_of(ms: u64) -> String {
    let t = local(ms);
    format!("{:04}-{:02}-{:02}", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday)
}

/// The time of day at a moment, `14:05`.
pub fn clock_of(ms: u64) -> String {
    let t = local(ms);
    format!("{:02}:{:02}", t.tm_hour, t.tm_min)
}

pub fn weekday_of(ms: u64) -> &'static str {
    WEEKDAYS[local(ms).tm_wday.rem_euclid(7) as usize]
}

/// The moment of a time of day on a date; None when there is no such date.
pub fn to_ms(date: &str, hour: u8, minute: u8) -> Option<u64> {
    let parts: Vec<&str> = date.split('-').collect();
    let [y, m, d] = parts[..] else { return None };
    if (y.len(), m.len(), d.len()) != (4, 2, 2) {
        return None;
    }
    let (y, m, d): (i32, i32, i32) = (y.parse().ok()?, m.parse().ok()?, d.parse().ok()?);
    // SAFETY: a tm of zeros is a valid one, and mktime reads and writes only it.
    let (secs, back) = unsafe {
        let mut t: libc::tm = std::mem::zeroed();
        (t.tm_year, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_isdst) = (y - 1900, m - 1, d, i32::from(hour), i32::from(minute), -1);
        (libc::mktime(&mut t), t)
    };
    // the 30th of February would be the 2nd of March
    ((back.tm_year, back.tm_mon, back.tm_mday) == (y - 1900, m - 1, d)).then_some(())?;
    u64::try_from(secs).ok().map(|s| s * 1000)
}

/// When a date begins; 0 for what is not a date.
pub fn midnight(date: &str) -> u64 {
    to_ms(date, 0, 0).unwrap_or(0)
}

/// A time of day as people write it: `15:00`, `3 PM`, `3:30pm`.
pub fn parse_clock(text: &str) -> Option<(u8, u8)> {
    let text = text.trim().to_ascii_lowercase().replace('.', "");
    let (digits, half) = match (text.strip_suffix("am"), text.strip_suffix("pm")) {
        (Some(rest), _) => (rest.trim_end(), Some(0)),
        (_, Some(rest)) => (rest.trim_end(), Some(12)),
        _ => (text.as_str(), None),
    };
    let (h, m) = digits.split_once(':').unwrap_or((digits, "00"));
    if h.is_empty() || h.len() > 2 || m.len() != 2 || !(h.to_string() + m).bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    let (hour, minute): (u8, u8) = (h.parse().ok()?, m.parse().ok()?);
    let hour = match half {
        None if hour < 24 => hour,
        Some(add) if (1..=12).contains(&hour) => hour % 12 + add,
        _ => return None,
    };
    (minute < 60).then_some((hour, minute))
}
