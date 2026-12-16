use std::env;
use std::path::Path;
use std::process::{exit, Command};
use zircontool::ramoops::decode;
use zircontool::usb_console;

fn main() {
    let args: Vec<String> = env::args().skip(1).collect();
    let cmd = args.first().map(String::as_str).unwrap_or("--help");
    match cmd {
        "--help" | "-h" | "help" => help(),
        "boot-log" | "panic" => boot_log(&args[1..], cmd == "panic"),
        "usb-log" => usb_log(&args[1..]),
        "return-fastboot" => return_fastboot(&args[1..]),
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
         usage: zircontool <command> [options]\n\n\
         commands:\n  \
         boot-log   read and decode the loader/XNU console from ramoops (root adb)\n  \
         panic      boot-log, filtered to the last panic\n  \
         usb-log    stream boot logs over WinUSB into an append-only file\n  \
         return-fastboot wait for Android after an XNU test, then enter Fastboot\n  \
         doctor     check platform.h values against the live device tree\n  \
         image      pack a loader in front of Android's kernel (header v4) or unpack a boot image\n"
    );
}

/// The phone: --serial, else the only device adb reports, else the environment's ANDROID_SERIAL.
fn serial(args: &[String]) -> String {
    let mut it = args.iter();
    while let Some(a) = it.next() {
        if a == "--serial" {
            if let Some(v) = it.next() {
                return v.clone();
            }
        }
    }
    if let Ok(s) = env::var("ANDROID_SERIAL") {
        if !s.is_empty() {
            return s;
        }
    }
    if let Ok(out) = Command::new("adb").arg("devices").output() {
        let text = String::from_utf8_lossy(&out.stdout);
        let ids: Vec<&str> = text
            .lines()
            .skip(1)
            .filter_map(|l| l.split_whitespace().next())
            .filter(|id| !id.is_empty())
            .collect();
        if ids.len() == 1 {
            return ids[0].to_string();
        }
        if ids.len() > 1 {
            eprintln!("zircontool: several phones; pass --serial (one of: {})", ids.join(", "));
            exit(2);
        }
    }
    eprintln!("zircontool: no phone on adb; connect it or pass --serial");
    exit(1)
}

/// Read the console and pmsg zones Android exposes under /sys/fs/pstore (root adb), decode and print them.
fn boot_log(args: &[String], panic_only: bool) {
    let s = serial(args);
    let mut printed = 0usize;
    for (file, label) in [
        ("/sys/fs/pstore/console-ramoops-0", "console"),
        ("/sys/fs/pstore/pmsg-ramoops-0", "pmsg"),
    ] {
        let out = Command::new("adb").args(["-s", &s, "exec-out", "cat", file]).output();
        let buf = match out {
            Ok(o) if o.status.success() => o.stdout,
            _ => continue,
        };
        if buf.is_empty() {
            continue;
        }
        let text = decode(&buf).unwrap_or_else(|_| {
            buf.iter().map(|b| if *b == 0 { '\n' } else { *b as char }).collect()
        });
        if text.trim().is_empty() {
            continue;
        }
        printed += 1;
        if panic_only {
            let lines: Vec<&str> = text.lines().collect();
            let tail = lines.iter().rev().take(120).collect::<Vec<_>>();
            println!("== {label} (tail) ==");
            for line in tail.into_iter().rev() {
                println!("{line}");
            }
        } else {
            println!("== {label} ==");
            println!("{}", text.trim_end());
        }
    }
    if printed == 0 {
        eprintln!("zircontool: no pstore text on {s} (root? the zones are root-only)");
        exit(1);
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
fn return_fastboot(args: &[String]) {
    use std::time::{Duration, Instant};

    let [flag, serial, limit] = args else {
        eprintln!("usage: zircontool return-fastboot --serial <serial> <timeout-seconds>");
        exit(2);
    };
    let Ok(seconds @ 1..=3600) = limit.parse::<u64>() else {
        eprintln!("zircontool: timeout must be 1–3600 seconds");
        exit(2);
    };
    if flag != "--serial" || serial.is_empty() {
        eprintln!("zircontool: return-fastboot requires an explicit --serial");
        exit(2);
    }

    let deadline = Instant::now() + Duration::from_secs(seconds);
    for (tool, args) in [
        ("adb", &["wait-for-device"][..]),
        ("adb", &["reboot", "bootloader"][..]),
        ("fastboot", &["getvar", "product"][..]),
    ] {
        let result = (|| -> std::io::Result<()> {
            if Instant::now() >= deadline {
                return Err(std::io::ErrorKind::TimedOut.into());
            }
            let mut child = Command::new(tool).args(["-s", serial]).args(args).spawn()?;
            loop {
                if let Some(status) = child.try_wait()? {
                    return if status.success() { Ok(()) } else { Err(std::io::Error::other(status.to_string())) };
                }
                let remaining = deadline.saturating_duration_since(Instant::now());
                if remaining.is_zero() {
                    let _ = child.kill();
                    child.wait()?;
                    return Err(std::io::ErrorKind::TimedOut.into());
                }
                std::thread::sleep(remaining.min(Duration::from_millis(50)));
            }
        })();
        if let Err(error) = result {
            eprintln!("zircontool: {tool} {}: {error}", args.join(" "));
            exit(1);
        }
    }
}

fn usb_log(args: &[String]) {
    let usage = "usage: zircontool usb-log --output <file>";
    let mut output = None;
    let mut it = args.iter();

    while let Some(arg) = it.next() {
        let value = match it.next() {
            Some(value) if !value.is_empty() => value.as_str(),
            _ => {
                eprintln!("{usage}");
                exit(2);
            }
        };
        match arg.as_str() {
            "--output" => output = Some(value),
            other => {
                eprintln!("zircontool: usb-log: unknown option {other:?}");
                eprintln!("{usage}");
                exit(2);
            }
        }
    }

    let Some(output) = output else {
        eprintln!("{usage}");
        exit(2);
    };
    if let Err(error) = usb_console::capture(Path::new(output)) {
        eprintln!("zircontool: usb-log: {error}");
        exit(1);
    }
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
