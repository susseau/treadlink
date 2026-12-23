package token

import (
	"context"
	"errors"
	"fmt"
	"log"
	"sync"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const (
	// A token this close to its end could expire on the way to Garmin
	expiryMargin = time.Minute
	// A refresh does not end with the request, so it needs a limit of its own
	refreshTimeout = 30 * time.Second
	dailyInterval  = 24 * time.Hour
	dailyCheck     = time.Minute
	dailyRetry     = time.Hour
)

// Source hands out the access token for Garmin requests and keeps the token of the file fresh.
type Source struct {
	file    File
	refresh func(context.Context, garmin.Token) (garmin.Token, error)

	mutex sync.Mutex
	// running is the refresh in progress; there is at most one
	running *refreshRun
	// rejectedRefreshToken is the refresh token Garmin rejected. It is compared with the file, so
	// a new login lifts the rejection by itself. It is lost on a restart, and the first refresh
	// finds it out again.
	rejectedRefreshToken string
}

func NewSource(file File, refresh func(context.Context, garmin.Token) (garmin.Token, error)) *Source {
	return &Source{file: file, refresh: refresh}
}

// Access reads the file on every call, so a new login works without a restart. An expired token
// is refreshed first.
func (s *Source) Access(ctx context.Context) (string, error) {
	return s.accessUnless(ctx, isExpired)
}

// Renew returns another token than access, which Garmin rejected: the one a refresh or a login
// already put in the file, or a freshly refreshed one.
func (s *Source) Renew(ctx context.Context, access string) (string, error) {
	return s.accessUnless(ctx, func(stored garmin.Token) bool {
		return stored.AccessToken == access || isExpired(stored)
	})
}

// Reject remembers that Garmin accepts neither access nor a token refreshed from it. A token
// that is no longer in the file is skipped: a new login could come during the request.
func (s *Source) Reject(access string) {
	s.mutex.Lock()
	defer s.mutex.Unlock()
	stored, err := s.file.Read()
	if err != nil || stored.AccessToken != access {
		return
	}
	s.rejectedRefreshToken = stored.RefreshToken
}

// LoginRequired reads the file on every call and does not ask Garmin.
func (s *Source) LoginRequired() bool {
	s.mutex.Lock()
	defer s.mutex.Unlock()
	stored, err := s.file.Read()
	if err != nil {
		log.Printf("token state: %v", err)
		return true
	}
	return stored.RefreshToken == s.rejectedRefreshToken
}

// Run refreshes the token once a day until ctx ends, so the refresh token does not grow old
// when nobody asks for a workout.
func (s *Source) Run(ctx context.Context) {
	check := time.NewTicker(dailyCheck)
	defer check.Stop()
	var failedAt time.Time
	for {
		if failedAt.IsZero() || time.Since(failedAt) >= dailyRetry {
			if err := s.refreshDaily(ctx); err != nil {
				log.Printf("daily token refresh: %v", err)
				failedAt = time.Now()
			}
		}
		select {
		case <-ctx.Done():
			return
		case <-check.C:
		}
	}
}

func isExpired(stored garmin.Token) bool {
	return time.Until(stored.ExpiresAt) < expiryMargin
}

// accessUnless returns the access token of the file, or a refreshed one when the token of the
// file is stale.
func (s *Source) accessUnless(ctx context.Context, stale func(garmin.Token) bool) (string, error) {
	s.mutex.Lock()
	stored, err := s.usable()
	if err != nil {
		s.mutex.Unlock()
		return "", err
	}
	if !stale(stored) {
		s.mutex.Unlock()
		return stored.AccessToken, nil
	}
	run := s.joinRefresh(stored)
	s.mutex.Unlock()
	return run.wait(ctx)
}

// refreshDaily refreshes the token of the file when it is a day old. Without a usable token
// there is nothing to do until a login.
func (s *Source) refreshDaily(ctx context.Context) error {
	s.mutex.Lock()
	stored, err := s.usable()
	if err != nil || time.Since(stored.RefreshedAt) < dailyInterval {
		s.mutex.Unlock()
		return nil
	}
	run := s.joinRefresh(stored)
	s.mutex.Unlock()
	_, err = run.wait(ctx)
	return err
}

// usable returns the token of the file unless Garmin rejected it. The caller holds the mutex.
func (s *Source) usable() (garmin.Token, error) {
	stored, err := s.file.Read()
	if err != nil {
		return garmin.Token{}, err
	}
	if stored.RefreshToken == s.rejectedRefreshToken {
		return garmin.Token{}, fmt.Errorf("garmin rejected the token of the file: %w", garmin.ErrLoginRequired)
	}
	return stored, nil
}

// joinRefresh returns the refresh in progress, or starts one of old. The caller holds the mutex.
func (s *Source) joinRefresh(old garmin.Token) *refreshRun {
	if s.running != nil {
		return s.running
	}
	run := &refreshRun{done: make(chan struct{})}
	s.running = run
	// Garmin issues a new refresh token with every refresh, and a refresh cut short could lose
	// it. So the refresh runs apart from the request that started it, and outlives it.
	go func() {
		ctx, cancel := context.WithTimeout(context.Background(), refreshTimeout)
		defer cancel()
		run.token, run.err = s.exchange(ctx, old)
		s.mutex.Lock()
		s.running = nil
		s.mutex.Unlock()
		close(run.done)
	}()
	return run
}

// exchange refreshes old at Garmin and puts the new token in the file.
func (s *Source) exchange(ctx context.Context, old garmin.Token) (garmin.Token, error) {
	renewed, err := s.refresh(ctx, old)
	if errors.Is(err, garmin.ErrUnauthorized) {
		s.mutex.Lock()
		s.rejectedRefreshToken = old.RefreshToken
		s.mutex.Unlock()
		return garmin.Token{}, fmt.Errorf("%w: %w", garmin.ErrLoginRequired, err)
	}
	if err != nil {
		return garmin.Token{}, err
	}
	// The request still gets the new token: it is valid even when the file could not take it
	if err := s.file.Replace(old, renewed); err != nil {
		log.Printf("token refresh: %v", err)
	}
	return renewed, nil
}

// refreshRun is one refresh; token and err are set before done is closed.
type refreshRun struct {
	done  chan struct{}
	token garmin.Token
	err   error
}

// wait returns the access token of the finished refresh, or the end of ctx when it comes first.
func (r *refreshRun) wait(ctx context.Context) (string, error) {
	select {
	case <-r.done:
		return r.token.AccessToken, r.err
	case <-ctx.Done():
		return "", fmt.Errorf("token refresh: %w", ctx.Err())
	}
}
