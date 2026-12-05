//! One audio producer and one geometry worker. Only independent anatomical
//! measurements cross cores. The canonical acoustic state never leaves the
//! audio owner. A missed prediction uses the ordinary synchronous solver.
use crate::anatomy::human::{AreaLaw, HumanArtic, HumanBody, HumanFrame, HumanVocalTract,
                            BODY_MALE, BODY_FEMALE, BODY_CHILD, NEUTRAL};
use core::cell::UnsafeCell;
use core::sync::atomic::{AtomicU32, Ordering};

const FREE: u32 = 0;
const QUEUED: u32 = 1;
const READY: u32 = 2;

struct Job {
    model: usize,
    pose: HumanArtic,
    models: [HumanVocalTract; 3],
    frame: HumanFrame,
}

impl core::fmt::Debug for GeometryWorker {
    fn fmt(&self, f: &mut core::fmt::Formatter<'_>) -> core::fmt::Result { f.write_str("GeometryWorker") }
}

pub struct GeometryWorker {
    state: AtomicU32,
    submitted: AtomicU32,
    adopted: AtomicU32,
    job: UnsafeCell<Job>,
}

// QUEUED gives the worker exclusive access until its release-store of READY.
// FREE and READY belong exclusively to the audio-side producer.
unsafe impl Sync for GeometryWorker {}

impl GeometryWorker {
    pub fn new() -> Self {
        Self {
            state: AtomicU32::new(FREE),
            submitted: AtomicU32::new(0),
            adopted: AtomicU32::new(0),
            job: UnsafeCell::new(Job {
                model: 0, pose: NEUTRAL, frame: HumanFrame::with_capacity(),
                models: [BODY_MALE, BODY_FEMALE, BODY_CHILD].map(HumanVocalTract::new),
            }),
        }
    }

    pub fn submit(&self, body: HumanBody, law: AreaLaw, pose: HumanArtic) {
        let state = self.state.load(Ordering::Acquire);
        if state == QUEUED { return; }
        let Some(model) = [BODY_MALE, BODY_FEMALE, BODY_CHILD].iter().position(|b| *b == body) else { return };
        let job = unsafe { &mut *self.job.get() };
        if state == READY && job.model == model && job.pose == pose && job.models[model].area_law == law { return; }
        job.model = model;
        job.pose = pose;
        job.models[model].area_law = law;
        self.submitted.fetch_add(1, Ordering::Relaxed);
        self.state.store(QUEUED, Ordering::Release);
        #[cfg(all(target_arch="aarch64",target_os="none"))]
        unsafe { core::arch::asm!("sev", options(nostack, preserves_flags)); }
    }

    pub fn process(&self) -> bool {
        if self.state.load(Ordering::Acquire) != QUEUED { return false; }
        let job = unsafe { &mut *self.job.get() };
        job.models[job.model].compute(&job.pose, &mut job.frame);
        self.state.store(READY, Ordering::Release);
        true
    }

    pub fn collect(&self, pose: &HumanArtic, tract: &mut HumanVocalTract, dst: &mut HumanFrame) -> bool {
        if self.state.load(Ordering::Acquire) != READY { return false; }
        let job = unsafe { &*self.job.get() };
        let source = &job.models[job.model];
        if job.pose != *pose || source.body != tract.body || source.area_law != tract.area_law { return false; }
        tract.contact_tip = source.contact_tip;
        tract.contact_tip_n = source.contact_tip_n;
        tract.contact_body = source.contact_body;
        tract.contact_body_n = source.contact_body_n;
        dst.copy_prepared(&job.frame);
        self.adopted.fetch_add(1, Ordering::Relaxed);
        self.state.store(FREE, Ordering::Release);
        true
    }

    pub fn stats(&self) -> (u32, u32) {
        (self.submitted.load(Ordering::Relaxed), self.adopted.load(Ordering::Relaxed))
    }
}
