// Package api serves today's workout to the TreadLink panel.
package api

import (
	"context"
	"encoding/json"
	"errors"
	"log"
	"net/http"
	"slices"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/today"
	"github.com/susseau/treadlink/garmin-sync/internal/workout"
)

const (
	// The panel waits 20 s, so it still gets the refusal of a silent Garmin
	answerTimeout = 15 * time.Second
	// Both a refusal of the workout and a state of the service
	codeLoginRequired = "login_required"
)

type Config struct {
	Today         func(context.Context) (today.Workout, error)
	LoginRequired func() bool
	// Origins are the panel addresses allowed to read the answers
	Origins []string
	Version string
}

func New(config Config) http.Handler {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /api/workout/today", config.serveToday)
	mux.HandleFunc("GET /api/health", config.serveHealth)
	return allowOrigins(config.Origins, mux)
}

func (c Config) serveToday(w http.ResponseWriter, r *http.Request) {
	ctx, cancel := context.WithTimeout(r.Context(), answerTimeout)
	defer cancel()
	todayWorkout, err := c.Today(ctx)
	if err != nil {
		log.Printf("workout today: %v", err)
		status, body := refusalOf(err)
		writeJSON(w, status, body)
		return
	}
	writeJSON(w, http.StatusOK, todayWorkout)
}

func (c Config) serveHealth(w http.ResponseWriter, _ *http.Request) {
	status := "ok"
	if c.LoginRequired() {
		status = codeLoginRequired
	}
	writeJSON(w, http.StatusOK, health{Status: status, Version: c.Version})
}

type health struct {
	Status  string `json:"status"`
	Version string `json:"version"`
}

type refusal struct {
	Error  string `json:"error"`
	Reason string `json:"reason,omitempty"`
}

func refusalOf(err error) (int, refusal) {
	var unsupported workout.RefusalError
	switch {
	case errors.Is(err, today.ErrRestDay):
		return http.StatusNotFound, refusal{Error: "rest_day"}
	case errors.Is(err, today.ErrNoWorkout):
		return http.StatusNotFound, refusal{Error: "no_workout"}
	case errors.As(err, &unsupported):
		return http.StatusUnprocessableEntity,
			refusal{Error: "unsupported_workout", Reason: unsupported.Reason}
	case errors.Is(err, garmin.ErrLoginRequired):
		return http.StatusServiceUnavailable, refusal{Error: codeLoginRequired}
	default:
		return http.StatusBadGateway, refusal{Error: "garmin_error"}
	}
}

// allowOrigins lets only the listed panel addresses read an answer, a refusal included.
func allowOrigins(origins []string, next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		// Vary keeps a shared cache from giving one origin the answer made for another
		w.Header().Add("Vary", "Origin")
		if origin := r.Header.Get("Origin"); slices.Contains(origins, origin) {
			w.Header().Set("Access-Control-Allow-Origin", origin)
		}
		next.ServeHTTP(w, r)
	})
}

func writeJSON(w http.ResponseWriter, status int, body any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	if err := json.NewEncoder(w).Encode(body); err != nil {
		log.Printf("write response: %v", err)
	}
}
