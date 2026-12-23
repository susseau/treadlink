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
	entries, err := s.Garmin.Plan(ctx, accessToken, date)
	if err != nil {
		return Workout{}, err
	}
	entry, found := runOf(entries, date)
	if !found {
		return Workout{}, errors.New("no running workout in the plan for today")
	}
	source, err := s.Garmin.Workout(ctx, accessToken, entry.WorkoutUUID)
	if err != nil {
		return Workout{}, err
	}
	steps, err := workout.Convert(source)
	if err != nil {
		return Workout{}, err
	}
	return Workout{Name: source.Name, Date: date, Steps: steps}, nil
}

func runOf(entries []garmin.PlanEntry, date string) (garmin.PlanEntry, bool) {
	for _, entry := range entries {
		if entry.Date == date && entry.Sport == sportOfPlan && !entry.IsRestDay {
			return entry, true
		}
	}
	return garmin.PlanEntry{}, false
}
