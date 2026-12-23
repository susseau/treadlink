// Package today picks the workout the Garmin plan has for the current day.
package today

import (
	"context"
	"errors"
	"fmt"
	"time"
	// The service image has no zone files, so the zones are built in
	_ "time/tzdata"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/workout"
)

const (
	planZone    = "Europe/Warsaw"
	dateLayout  = "2006-01-02"
	sportOfPlan = "running"
)

var (
	// ErrRestDay means the plan has only rest today.
	ErrRestDay = errors.New("rest day in the plan for today")
	// ErrNoWorkout means the plan has no run today, or there is no plan.
	ErrNoWorkout = errors.New("no running workout in the plan for today")
)

// Workout is today's workout in the format of POST /api/workout/start of the device, with the
// name and the date added.
type Workout struct {
	Name  string         `json:"name"`
	Date  string         `json:"date"`
	Steps []workout.Item `json:"steps"`
}

type Garmin interface {
	Plan(ctx context.Context, accessToken, date string) ([]garmin.PlanEntry, error)
	Workout(ctx context.Context, accessToken, uuid string) (garmin.Workout, error)
}

type Tokens interface {
	Access(ctx context.Context) (string, error)
}

type Service struct {
	Garmin Garmin
	Tokens Tokens
	Now    func() time.Time
}

// Today returns the first running workout the plan has for the current day in Warsaw.
func (s *Service) Today(ctx context.Context) (Workout, error) {
	zone, err := time.LoadLocation(planZone)
	if err != nil {
		return Workout{}, fmt.Errorf("load zone %s: %w", planZone, err)
	}
	date := s.Now().In(zone).Format(dateLayout)
	accessToken, err := s.Tokens.Access(ctx)
	if err != nil {
		return Workout{}, err
	}
	source, err := s.fetchPlanned(ctx, accessToken, date)
	if errors.Is(err, garmin.ErrUnauthorized) {
		return Workout{}, fmt.Errorf("%w: %w", garmin.ErrLoginRequired, err)
	}
	if err != nil {
		return Workout{}, err
	}
	steps, err := workout.Convert(source)
	if err != nil {
		return Workout{}, err
	}
	return Workout{Name: source.Name, Date: date, Steps: steps}, nil
}

// fetchPlanned returns the workout the plan has on date.
func (s *Service) fetchPlanned(ctx context.Context, accessToken, date string) (garmin.Workout, error) {
	entries, err := s.Garmin.Plan(ctx, accessToken, date)
	if err != nil {
		return garmin.Workout{}, err
	}
	run, err := runOf(entries, date)
	if err != nil {
		return garmin.Workout{}, err
	}
	if run.WorkoutUUID == "" {
		return garmin.Workout{}, workout.RefusalError{Reason: workout.ReasonNoDetails}
	}
	return s.Garmin.Workout(ctx, accessToken, run.WorkoutUUID)
}

// runOf returns the first run on date. Without one, it is a rest day only when the plan has
// nothing but rest on that date.
func runOf(entries []garmin.PlanEntry, date string) (garmin.PlanEntry, error) {
	hasRest, hasOtherSport := false, false
	for _, entry := range entries {
		switch {
		case entry.Date != date:
			continue
		case entry.IsRestDay:
			hasRest = true
		case entry.Sport == sportOfPlan:
			return entry, nil
		default:
			hasOtherSport = true
		}
	}
	if hasRest && !hasOtherSport {
		return garmin.PlanEntry{}, ErrRestDay
	}
	return garmin.PlanEntry{}, ErrNoWorkout
}
