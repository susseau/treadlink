package recording

import (
	"context"
	"errors"
	"log"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/treadlink"
)

const (
	idleInterval    = 10 * time.Minute
	pendingInterval = time.Minute
	// A device that stays unreachable this long after a pending workout is probably switched off
	pendingMemory = 10 * time.Minute
	checkTimeout  = 30 * time.Second
)

// Recorder copies finished workouts from TreadLink, which keeps only the last one, to the store.
type Recorder struct {
	TreadLink *treadlink.Client
	Store     Store
	Now       func() time.Time
}

// Run checks at once and then until ctx ends: every pendingInterval around a pending workout,
// otherwise every idleInterval. A failed check never ends it: the next one tries again.
func (r *Recorder) Run(ctx context.Context) {
	var lastPending time.Time
	var lastError string
	for {
		started := time.Now()
		pending, err := r.checkInTime(ctx)
		// A check cut by the end of the service is not a failure
		if ctx.Err() != nil {
			return
		}
		lastError = logNewError(err, lastError)
		if pending {
			lastPending = started
		} else if err == nil {
			lastPending = time.Time{}
		}

		// Counted from the start of the check, so a slow check does not shift the next one
		next := started.Add(intervalAfter(started.Sub(lastPending)))
		select {
		case <-ctx.Done():
			return
		case <-time.After(time.Until(next)):
		}
	}
}

func (r *Recorder) checkInTime(ctx context.Context) (pending bool, err error) {
	limited, cancel := context.WithTimeout(ctx, checkTimeout)
	defer cancel()
	return r.Check(limited)
}

// logNewError logs err unless the previous check failed with the same text, and returns the text
// to compare the next error with. It is empty after a successful check.
func logNewError(err error, previous string) string {
	if err == nil {
		return ""
	}
	text := err.Error()
	if text != previous {
		log.Printf("saving workouts: %s", text)
	}
	return text
}

func intervalAfter(sincePending time.Duration) time.Duration {
	if sincePending < pendingMemory {
		return pendingInterval
	}
	return idleInterval
}

// Check saves the last workout when it is over and not saved yet. pending means a workout is in
// progress or still waits to be saved.
func (r *Recorder) Check(ctx context.Context) (pending bool, err error) {
	workout, err := r.TreadLink.Workout(ctx)
	if err != nil {
		return false, err
	}
	if !workout.IsOver() {
		return true, nil
	}
	if workout.TraceRows == 0 {
		return false, nil
	}
	if err := r.saveIfMissing(ctx, workout); err != nil {
		return true, err
	}
	return false, nil
}

func (r *Recorder) saveIfMissing(ctx context.Context, workout treadlink.Workout) error {
	saved, err := r.Store.Has(workout.ID)
	if err != nil || saved {
		return err
	}
	if err := r.save(ctx, workout); err != nil {
		return err
	}
	log.Printf("workout %s saved", workout.ID)
	return nil
}

// save reads the state again after the download, because files read around the start of the next
// workout may come from two workouts.
func (r *Recorder) save(ctx context.Context, workout treadlink.Workout) error {
	files, err := r.TreadLink.Files(ctx)
	if err != nil {
		return err
	}
	after, err := r.TreadLink.Workout(ctx)
	if err != nil {
		return err
	}
	if after != workout {
		return errors.New("the workout changed during the download")
	}
	return r.Store.Save(r.Now(), workout.ID, files)
}
