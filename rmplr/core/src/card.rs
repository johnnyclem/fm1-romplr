//! Find the SD card that holds `patches/bank.txt` without touching internal storage.

/// Mount points from `/proc/mounts`, with `\040` restored to a space.
pub fn mount_points(mounts: &str) -> Vec<String> {
    mounts
        .lines()
        .filter_map(|line| line.split_whitespace().nth(1))
        .map(unescape_mount)
        .filter(|point| point != "/")
        .collect()
}

pub fn unescape_mount(field: &str) -> String {
    let mut out = String::with_capacity(field.len());
    let bytes = field.as_bytes();
    let mut index = 0;
    while index < bytes.len() {
        if bytes[index] == b'\\' && index + 3 < bytes.len() {
            let octal = &field[index + 1..index + 4];
            if let Ok(value) = u8::from_str_radix(octal, 8) {
                out.push(value as char);
                index += 4;
                continue;
            }
        }
        out.push(bytes[index] as char);
        index += 1;
    }
    out
}

/// Longest mount whose `has_bank` predicate is true.
pub fn pick_library_mount(mounts: &str, mut has_bank: impl FnMut(&str) -> bool) -> Option<String> {
    mount_points(mounts)
        .into_iter()
        .filter(|point| has_bank(point))
        .max_by_key(String::len)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn picks_the_labeled_card_and_skips_root() {
        let mounts = "\
/dev/root / ext4 ro 0 0
/dev/mmcblk0p7 /data ext4 rw 0 0
/dev/mmcblk1p1 /media/NO\\040NAME vfat rw,noexec 0 0
";
        let found = pick_library_mount(mounts, |point| point == "/media/NO NAME").unwrap();
        assert_eq!(found, "/media/NO NAME");
    }
}
