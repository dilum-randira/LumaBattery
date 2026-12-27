fn main() {
    println!("cargo:rerun-if-changed=src/windows.c");
    if std::env::var("CARGO_CFG_TARGET_OS").unwrap() != "windows" { return; }
    let path = std::env::var("OUT_DIR").unwrap();
    let status = std::process::Command::new("cl.exe")
        .args(["/nologo", "/c", "/O2", "/MD", "/utf-8", "/std:c11", "src/windows.c"])
        .arg(format!("/Fo{path}/windows.obj")).status().expect("Use an x64 Visual Studio developer shell");
    assert!(status.success());
    println!("cargo:rustc-link-arg={path}/windows.obj");
    for lib in ["user32", "gdi32", "setupapi", "kernel32", "dwmapi", "shell32", "comdlg32", "advapi32"] {
        println!("cargo:rustc-link-lib={lib}");
    }
}
