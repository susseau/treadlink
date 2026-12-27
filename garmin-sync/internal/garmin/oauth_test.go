// Tests the login and the token refresh of the Garmin client against a substituted Garmin login server.
// Nothing to clean up: every server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./internal/garmin
package garmin_test

import (
	"context"
	"errors"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"sync/atomic"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const tokenPath = "/di-oauth2-service/oauth/token"

var oldToken = garmin.Token{AccessToken: "access-1", RefreshToken: "refresh-1", ClientID: "client-1"}

func TestRefresh(t *testing.T) {
	t.Run("refresh", refresh)
	t.Run("refresh without a new refresh token", refreshWithoutANewRefreshToken)
	t.Run("refresh rejected", refreshRejected)
}

func TestExchange(t *testing.T) {
	t.Run("exchange", exchange)
	t.Run("exchange failed", exchangeFailed)
}

func refresh(t *testing.T) {
	client := garminWithRefresh(t, answer{http.StatusOK,
		`{"access_token":"access-2","refresh_token":"refresh-2","expires_in":65955}`})

	before := time.Now()
	got, err := client.Refresh(context.Background(), oldToken)
	after := time.Now()

	if err != nil {
		t.Fatalf("Refresh: %v", err)
	}
	if got.AccessToken != "access-2" || got.RefreshToken != "refresh-2" || got.ClientID != "client-1" {
		t.Errorf("token = %q, %q of %q, want access-2, refresh-2 of client-1",
			got.AccessToken, got.RefreshToken, got.ClientID)
	}
	assertTokenTimes(t, got, before, after)
}

func refreshWithoutANewRefreshToken(t *testing.T) {
	client := garminWithRefresh(t, answer{http.StatusOK, `{"access_token":"access-2","expires_in":65955}`})

	got, err := client.Refresh(context.Background(), oldToken)

	if err != nil {
		t.Fatalf("Refresh: %v", err)
	}
	if got.AccessToken != "access-2" || got.RefreshToken != "refresh-1" {
		t.Errorf("token = %q, %q, want access-2, refresh-1", got.AccessToken, got.RefreshToken)
	}
}

func refreshRejected(t *testing.T) {
	t.Run("400 and 401 reject the token", func(t *testing.T) {
		for _, status := range []int{http.StatusBadRequest, http.StatusUnauthorized} {
			_, err := garminWithRefresh(t, answer{status, `{}`}).Refresh(context.Background(), oldToken)

			if !errors.Is(err, garmin.ErrUnauthorized) {
				t.Errorf("HTTP %d: error = %v, want ErrUnauthorized", status, err)
			}
		}
	})
	t.Run("429 and 500 are failures without private data", func(t *testing.T) {
		for _, status := range []int{http.StatusTooManyRequests, http.StatusInternalServerError} {
			_, err := garminWithRefresh(t, answer{status, "secret-body"}).Refresh(context.Background(), oldToken)

			assertOtherError(t, http.StatusText(status), err)
			for _, private := range []string{"refresh-1", "secret-body"} {
				if err != nil && strings.Contains(err.Error(), private) {
					t.Errorf("HTTP %d: error %q contains %q", status, err, private)
				}
			}
		}
	})
	t.Run("200 without a usable token is a failure", func(t *testing.T) {
		bodies := map[string]string{
			"no access_token": `{"refresh_token":"refresh-2","expires_in":65955}`,
			"expires_in 0":    `{"access_token":"access-2","refresh_token":"refresh-2","expires_in":0}`,
		}
		for name, body := range bodies {
			_, err := garminWithRefresh(t, answer{http.StatusOK, body}).Refresh(context.Background(), oldToken)

			assertOtherError(t, name, err)
		}
	})
}

func exchange(t *testing.T) {
	client, _ := garminWithToken(t, isExchangeOfTicket, answer{http.StatusOK,
		`{"access_token":"access-1","refresh_token":"refresh-1","expires_in":65955}`})

	before := time.Now()
	got, err := client.Exchange(context.Background(), "ST-1", "http://127.0.0.1:5000")
	after := time.Now()

	if err != nil {
		t.Fatalf("Exchange: %v", err)
	}
	if got.AccessToken != "access-1" || got.RefreshToken != "refresh-1" {
		t.Errorf("token = %q, %q, want access-1, refresh-1", got.AccessToken, got.RefreshToken)
	}
	if want := "GARMIN_CONNECT_MOBILE_ANDROID_DI_2025Q2"; got.ClientID != want {
		t.Errorf("ClientID = %q, want %q", got.ClientID, want)
	}
	assertTokenTimes(t, got, before, after)
}

func exchangeFailed(t *testing.T) {
	answers := map[string]answer{
		"HTTP 400":         {http.StatusBadRequest, `{"error":"secret-body ST-1"}`},
		"no refresh_token": {http.StatusOK, `{"access_token":"secret-body","expires_in":65955}`},
	}
	for name, failed := range answers {
		t.Run(name, func(t *testing.T) {
			client, requests := garminWithToken(t, isExchangeOfTicket, failed)

			_, err := client.Exchange(context.Background(), "ST-1", "http://127.0.0.1:5000")

			if err == nil {
				t.Fatal("Exchange returned no error")
			}
			for _, private := range []string{"ST-1", "secret-body"} {
				if strings.Contains(err.Error(), private) {
					t.Errorf("error %q contains %q", err, private)
				}
			}
			if got := requests.Load(); got != 1 {
				t.Errorf("Garmin got %d requests, want 1", got)
			}
		})
	}
}

// assertTokenTimes wants a token answered between before and after, valid for 65955 s.
func assertTokenTimes(t *testing.T, got garmin.Token, before, after time.Time) {
	t.Helper()
	if got.RefreshedAt.Before(before) || got.RefreshedAt.After(after) {
		t.Errorf("RefreshedAt = %v, want the moment of the answer, between %v and %v",
			got.RefreshedAt, before, after)
	}
	if want := got.RefreshedAt.Add(65955 * time.Second); !got.ExpiresAt.Equal(want) {
		t.Errorf("ExpiresAt = %v, want %v, 65955 s after the answer", got.ExpiresAt, want)
	}
}

// assertOtherError wants a failure that does not send the user to a new login.
func assertOtherError(t *testing.T, name string, err error) {
	t.Helper()
	if err == nil {
		t.Errorf("%s: Refresh returned no error", name)
	}
	if errors.Is(err, garmin.ErrUnauthorized) {
		t.Errorf("%s: error = %v, want one that is not ErrUnauthorized", name, err)
	}
}

func garminWithRefresh(t *testing.T, refreshed answer) *garmin.Client {
	t.Helper()
	client, _ := garminWithToken(t, isRefreshOfOldToken, refreshed)
	return client
}

// garminWithToken gives reply only to the expected request, and 404 to every other one. It also
// returns the number of all requests.
func garminWithToken(t *testing.T, isExpected func(*http.Request) bool, reply answer) (*garmin.Client, *atomic.Int32) {
	t.Helper()
	var requests atomic.Int32
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		requests.Add(1)
		if !isExpected(r) {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(reply.status)
		io.WriteString(w, reply.body)
	}))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), TokenURL: server.URL + tokenPath}, &requests
}

func isRefreshOfOldToken(r *http.Request) bool {
	// Basic of "client-1:" - the client identifier with an empty password
	return r.Method == http.MethodPost && r.URL.RequestURI() == tokenPath &&
		r.Header.Get("Authorization") == "Basic Y2xpZW50LTE6" &&
		r.PostFormValue("grant_type") == "refresh_token" &&
		r.PostFormValue("client_id") == "client-1" &&
		r.PostFormValue("refresh_token") == "refresh-1"
}

func isExchangeOfTicket(r *http.Request) bool {
	const grantType = "https://connectapi.garmin.com/di-oauth2-service/oauth/grant/service_ticket"
	// Basic of "GARMIN_CONNECT_MOBILE_ANDROID_DI_2025Q2:" - an empty password
	const authorization = "Basic R0FSTUlOX0NPTk5FQ1RfTU9CSUxFX0FORFJPSURfRElfMjAyNVEyOg=="
	return r.Method == http.MethodPost && r.URL.RequestURI() == tokenPath &&
		r.Header.Get("Authorization") == authorization &&
		r.PostFormValue("grant_type") == grantType &&
		r.PostFormValue("client_id") == "GARMIN_CONNECT_MOBILE_ANDROID_DI_2025Q2" &&
		r.PostFormValue("service_ticket") == "ST-1" &&
		r.PostFormValue("service_url") == "http://127.0.0.1:5000"
}
