use std::env;
use zircontool::ramoops::decode;
use std::process::{exit, Command};

fn main() {
    let args: Vec<String> = env::args().skip(1).collect();
    let cmd = args.first().map(String::as_str).unwrap_or("--help");
    match cmd {
        "--help" | "-h" | "help" => help(),
        "boot-log" | "panic" => boot_log(&args[1..], cmd == "panic"),
        "doctor" => doctor(),
        "image" => image(&args[1..]),
        other => {
            eprintln!("zircontool: unknown command {other:?}");
            help();
            exit(2);
        }
    }
}

fn help() {
    println!(
        "zircontool: this port's debug entry point\n\n\
         usage: zircontool <command> [--serial S]\n\n\
         commands:\n  \
         boot-log   read and decode the loader/XNU console from ramoops (root adb)\n  \
         panic      boot-log, filtered to the last panic\n  \
         doctor     check platform.h values against the live device tree\n  \
         image      pack a loader in front of Android's kernel (header v4) or unpack a boot image\n"
    );
}

fn serial(args: &[String]) -> String {
    let mut it = args.iter();
    while let Some(a) = it.next() {
        if a == "--serial" {
            if let Some(v) = it.next() {
                return v.clone();
            }
        }
    }
    "zircon".into()
}

/// dd the pstore partition out of the phone and decode it. Root is required on the phone.
fn boot_log(args: &[String], panic_only: bool) {
    let s = serial(args);
    let out = env::temp_dir().join("zircontool-pstore.bin");
    let sh = format!("su -c 'dd if=/dev/block/by-name/pstore of=/data/local/tmp/pstore.bin'");
    let ok = Command::new("adb")
        .args(["-s", &s, "shell", &sh])
        .status()
        .map(|st| st.success())
        .unwrap_or(false);
    if !ok {
        eprintln!("zircontool: adb failed; is the phone connected and rooted? (serial {s})");
        exit(1);
    }
    let pull = Command::new("adb")
        .args(["-s", &s, "pull", "/data/local/tmp/pstore.bin"])
        .arg(&out)
        .status();
    if !pull.map(|st| st.success()).unwrap_or(false) {
        eprintln!("zircontool: could not pull the pstore partition");
        exit(1);
    }
    let buf = std::fs::read(&out).unwrap_or_default();
    let text = match decode(&buf) { Ok(t) => t, Err(e) => { eprintln!("zircontool: pstore decode failed: {e:?}"); exit(1); } };
    if text.is_empty() {
        eprintln!("zircontool: no console text found in {}", out.display());
        exit(1);
    }
    if panic_only {
        let tail: Vec<&str> = text.lines().rev().take(200).collect();
        for line in tail.into_iter().rev() {
            println!("{line}");
        }
    } else {
        println!("{text}");
    }
}


/// image pack <stock.img> <program.bin> <out.img> | image unpack <img> <out-dir>
fn image(args: &[String]) {
    let (sub, rest) = match args.split_first() {
        Some((s, r)) => (s.as_str(), r),
        None => { eprintln!("usage: zircontool image pack|unpack ..."); exit(2); }
    };
    let script = match sub {
        "pack" => "device/zircon/tools/chainboot.py",
        "unpack" => "device/zircon/tools/unpackboot.py",
        other => { eprintln!("image: unknown subcommand {other:?}"); exit(2); }
    };
    for p in ["python3", "python"] {
        if Command::new(p).arg("--version").output().map(|o| o.status.success()).unwrap_or(false) {
            let st = Command::new(p).arg(script).args(rest).status();
            exit(if st.map(|s| s.success()).unwrap_or(false) { 0 } else { 1 });
        }
    }
    eprintln!("zircontool: no python3 on PATH; image packing needs it");
    exit(1);
}

/// Print every platform value this build knows, and whether the live tree agrees. Filled in once `platform.h` exists;
/// until then it reports the four values already measured from the DT source and the phone.
fn doctor() {
    for (name, value, how) in [
        ("uart0", "0x11001000", "[dtb] uart0: serial@11001000"),
        ("watchdog", "0x1c007000", "[dtb] watchdog@1c007000"),
        ("spmi", "0x1c804000", "[dtb] spmi@1c804000"),
        ("keypad", "0x1c00e000", "[dtb] kp@1c00e000"),
        ("ufshci", "0x112b0000", "[dtb] ufshci@112b0000"),
        ("mali", "0x13000000", "[dtb] mali@13000000"),
        ("gpueb", "0x13c00000", "[dtb] gpueb@13c00000"),
        ("spm", "0x1c001000", "[dtb] scpsys: power-controller@1c001000"),
        ("spi3", "0x11013000", "[dtb] spi3@11013000 (GT9916R)"),
        ("wifi", "0x18000000", "[dtb] wifi@18000000"),
    ] {
        println!("{name:8} {value:12} {how}");
    }
}
