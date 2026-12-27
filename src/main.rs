#![cfg_attr(windows, windows_subsystem = "windows")]

fn valid(value: u32) -> bool {
    value != 0 && value != u32::MAX
}

// The driver may report capacity above nominal. Preserve that information.
#[no_mangle]
pub extern "C" fn percentage(value: u32, reference: u32, allow_empty: i32) -> f64 {
    if !valid(reference) || value == u32::MAX || (value == 0 && allow_empty == 0) {
        return -1.0;
    }
    f64::from(value) * 100.0 / f64::from(reference)
}

#[no_mangle]
pub extern "C" fn wear(health: f64) -> f64 {
    if health < 0.0 { -1.0 } else { (100.0 - health).max(0.0) }
}

#[cfg(windows)]
extern "C" {
    fn dashboard(check: i32) -> i32;
}

fn main() {
    #[cfg(windows)]
    {
        let check = std::env::args().any(|a| a == "--self-test");
        std::process::exit(unsafe { dashboard(check as i32) });
    }
    #[cfg(not(windows))]
    eprintln!("LumaBattery requires Windows.");
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn separates_charge_and_health() {
        assert_eq!(percentage(18400, 36800, 1), 50.0);
        assert!((percentage(36800, 48000, 0) - 76.66667).abs() < 0.001);
    }
    #[test]
    fn missing_capacity() {
        for v in [0, u32::MAX] {
            assert_eq!(percentage(1, v, 0), -1.0);
            assert_eq!(percentage(v, 100, 0), -1.0);
        }
        assert_eq!(wear(-1.0), -1.0);
    }
    #[test]
    fn empty_battery() { assert_eq!(percentage(0, 100, 1), 0.0); }
    #[test]
    fn above_design() {
        assert_eq!(percentage(105, 100, 0), 105.0);
        assert_eq!(wear(105.0), 0.0);
        assert_eq!(wear(80.0), 20.0);
    }
}

#[no_mangle]
pub extern "C" fn average_watts(used_wh: f64, seconds: f64) -> f64 {
    if seconds < 60.0 || used_wh <= 0.0 || !used_wh.is_finite() || !seconds.is_finite() {
        return -1.0;
    }
    used_wh * 3600.0 / seconds
}

#[test]
fn discharge_rate() {
    assert_eq!(average_watts(5.0, 1800.0), 10.0);
    assert_eq!(average_watts(0.01, 10.0), -1.0);
    assert_eq!(average_watts(-1.0, 120.0), -1.0);
    assert_eq!(average_watts(f64::NAN, 300.0), -1.0);
}
