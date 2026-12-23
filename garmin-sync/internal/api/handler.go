// Package api serves today's workout to the TreadLink panel.
package api

import (
	"context"
	"encoding/json"
	"log"
	"net/http"
	"slices"

	"github.com/susseau/treadlink/garmin-sync/internal/today"
)

type Config struct {
	Today func(context.Context) (today.Workout, error)
	// Origins are the panel addresses allowed to read the answers
	Origins []string
}

func New(config Config) http.Handler {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /api/workout/today", func(w http.ResponseWriter, r *http.Request) {
		workout, err := config.Today(r.Context())
		if err != nil {
			log.Printf("workout today: %v", err)
			writeJSON(w, http.StatusBadGateway, map[string]string{"error": "garmin_error"})
			return
		}
		writeJSON(w, http.StatusOK, workout)
	})
	return allowOrigins(config.Origins, mux)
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
