package recording

import (
	"context"
	"errors"
	"log"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/treadlink"
)

const (
	checkInterval = 10 * time.Minute
	checkTimeout  = 30 * time.Second
)

// Recorder copies finished workouts from TreadLink, which keeps only the last one, to the store.
type Recorder struct {
	TreadLink *treadlink.Client
	Store     Store
	Now       func() time.Time
}

// Run checks at once and then every checkInterval until ctx ends. A failed check is only logged:
// the next one tries again.
func (r *Recorder) Run(ctx context.Context) {
	next := time.NewTicker(checkInterval)
	defer next.Stop()
	for {
		if err := r.checkInTime(ctx); err != nil {
			log.Printf("saving workouts: %v", err)
		}
		select {
		case <-ctx.Done():
			return
		case <-next.C:
		}
	}
}

func (r *Recorder) checkInTime(ctx context.Context) error {
	limited, cancel := context.WithTimeout(ctx, checkTimeout)
	defer cancel()
	_, err := r.Check(limited)
	return err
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
