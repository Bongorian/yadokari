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

// The audio core consumes the cross sections, not just the visual grid.
// An unusual model outside the arena bounds uses the synchronous path.
const MAX_SECTIONS: usize = 64;
struct Job {
    counts: [usize; 2],
    sections: [[f64; MAX_SECTIONS]; 4],
    lengths: (f64, f64),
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
                counts: [0; 2], sections: [[0.0; MAX_SECTIONS]; 4], lengths: (0.0, 0.0),
                model: 0, pose: NEUTRAL, frame: HumanFrame::with_capacity(),
                models: [BODY_MALE, BODY_FEMALE, BODY_CHILD].map(HumanVocalTract::new),
            }),
        }
    }

    pub fn submit(&self, body: HumanBody, law: AreaLaw, pose: HumanArtic, counts: [usize; 2]) {
        if counts.iter().any(|&n| n == 0 || n > MAX_SECTIONS) { return; }
        let state = self.state.load(Ordering::Acquire);
        if state == QUEUED { return; }
        let Some(model) = [BODY_MALE, BODY_FEMALE, BODY_CHILD].iter().position(|b| *b == body) else { return };
        let job = unsafe { &mut *self.job.get() };
        if state == READY && job.counts == counts && job.model == model && job.pose == pose && job.models[model].area_law == law { return; }
        job.counts = counts;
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
        let tract = &mut job.models[job.model];
        tract.compute(&job.pose, &mut job.frame);
        let [ph, oral, min_ph, min_oral] = &mut job.sections;
        let [n, m] = job.counts;
        job.lengths = tract.resample(&job.pose, &job.frame, &mut ph[..n], &mut oral[..m],
                                     Some(&mut min_ph[..n]), Some(&mut min_oral[..m]));
        self.state.store(READY, Ordering::Release);
        true
    }

    pub fn collect(&self, pose: &HumanArtic, tract: &mut HumanVocalTract, dst: &mut HumanFrame,
                   sections: &mut [alloc::vec::Vec<f64>; 4], lengths: &mut (f64, f64)) -> bool {
        if self.state.load(Ordering::Acquire) != READY { return false; }
        let job = unsafe { &*self.job.get() };
        let source = &job.models[job.model];
        if job.pose != *pose || source.body != tract.body || source.area_law != tract.area_law { return false; }
        if sections.iter().enumerate().any(|(i, s)| s.len() != job.counts[i % 2]) { return false; }
        for (out, src) in sections.iter_mut().zip(&job.sections) {
            let n = out.len();
            out.copy_from_slice(&src[..n]);
        }
        *lengths = job.lengths;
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
