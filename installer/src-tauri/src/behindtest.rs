// Compressing runs behind the computer's other work (main.rs, background):
// read back from the system itself, on each of the three.

use crate::{background, behind};

/// This thread's priority as the system has it: a larger one goes first
#[cfg(target_os = "macos")]
fn priority() -> i64 {
    let mut class = libc::qos_class_t::QOS_CLASS_UNSPECIFIED;
    let mut within = 0;
    // SAFETY: this thread's own class read into locals
    assert_eq!(unsafe { libc::pthread_get_qos_class_np(libc::pthread_self(), &mut class, &mut within) }, 0);
    // (none given: a thread like any other)
    if matches!(class, libc::qos_class_t::QOS_CLASS_UNSPECIFIED) { libc::qos_class_t::QOS_CLASS_DEFAULT as i64 } else { class as i64 }
}

#[cfg(windows)]
fn priority() -> i64 {
    use windows::Win32::System::Threading::{GetCurrentThread, GetThreadPriority};
    // SAFETY: this thread's own handle, which needs no closing
    unsafe { GetThreadPriority(GetCurrentThread()) as i64 }
}

#[cfg(target_os = "linux")]
fn priority() -> i64 {
    // SAFETY: numbers only; 0 is the thread that asks
    -(unsafe { libc::getpriority(libc::PRIO_PROCESS, 0) } as i64)
}

#[test]
fn background_work_goes_after_the_rest() {
    let before = priority();
    let there = behind(priority);
    assert!(there < before, "{there} is not behind {before}");
    // The thread that asked is as it was, and what was done comes back
    assert_eq!(priority(), before);
    assert_eq!(behind(|| "done"), "done");
    // A thread for the whole of its life, as the compressing ones are
    std::thread::spawn(move || {
        background();
        assert_eq!(priority(), there);
    }).join().unwrap();
    assert_eq!(priority(), before);
}
