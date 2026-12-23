// Tests the token source: the refresh on demand and once a day, a token file replaced by a new
// login, a token file that cannot take the new token, and a rejection remembered until that
// login. Time is the fake clock of testing/synctest and the refresh function is substituted, so
// nothing reaches the network.
// Nothing to clean up: the token file lives in t.TempDir, and t.Cleanup reopens the directory a
// test closed for writing.
// Run: go -C garmin-sync test ./internal/token
package token_test

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"sync"
	"testing"
	"testing/synctest"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/token"
)

var errNetwork = errors.New("network down")

func TestSource(t *testing.T) {
	t.Run("valid token", onFakeClock(validToken))
	t.Run("expired token", onFakeClock(expiredToken))
	t.Run("two requests, one refresh", onFakeClock(twoRequestsOneRefresh))
	t.Run("request ends before the refresh", onFakeClock(requestEndsBeforeTheRefresh))
	t.Run("rejected refresh", onFakeClock(rejectedRefresh))
	t.Run("new login after a rejection", onFakeClock(newLoginAfterARejection))
	t.Run("login during a refresh", onFakeClock(loginDuringARefresh))
	t.Run("token directory closed for writing", onFakeClock(tokenDirectoryClosedForWriting))
	t.Run("token file damaged during a refresh", onFakeClock(tokenFileDamagedDuringARefresh))
	t.Run("network error", onFakeClock(networkError))
	t.Run("renew", onFakeClock(renew))
	t.Run("reject", onFakeClock(reject))
	t.Run("reject after a new login", onFakeClock(rejectAfterANewLogin))
	t.Run("daily refresh", onFakeClock(dailyRefresh))
	t.Run("daily refresh after an error", onFakeClock(dailyRefreshAfterAnError))
	t.Run("daily refresh waits for a login", onFakeClock(dailyRefreshWaitsForALogin))
}

func onFakeClock(test func(*testing.T)) func(*testing.T) {
	return func(t *testing.T) { synctest.Test(t, test) }
}

func validToken(t *testing.T) {
	file := storedToken(t, tokenValidFor(2*time.Minute))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)

	access, err := source.Access(context.Background())

	if err != nil {
		t.Fatalf("Access: %v", err)
	}
	if access != "access-1" {
		t.Errorf("access token = %q, want access-1", access)
	}
	assertRefreshes(t, login, 0)
}

func expiredToken(t *testing.T) {
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)

	access, err := source.Access(context.Background())

	if err != nil {
		t.Fatalf("Access: %v", err)
	}
	if access != "access-2" {
		t.Errorf("access token = %q, want access-2", access)
	}
	assertStored(t, file, "access-2", "refresh-2")
	assertOnlyOwnerFile(t, file)
}

func twoRequestsOneRefresh(t *testing.T) {
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{delay: time.Second}
	source := token.NewSource(file, login.refresh)
	answers := make(chan string, 2)

	for range 2 {
		go func() {
			access, err := source.Access(context.Background())
			if err != nil {
				t.Errorf("Access: %v", err)
			}
			answers <- access
		}()
	}
	first, second := <-answers, <-answers

	if first != "access-2" || second != "access-2" {
		t.Errorf("access tokens = %q and %q, want access-2 twice", first, second)
	}
	assertRefreshes(t, login, 1)
}

func requestEndsBeforeTheRefresh(t *testing.T) {
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{delay: 5 * time.Second}
	source := token.NewSource(file, login.refresh)
	request, cancel := context.WithTimeout(context.Background(), time.Second)
	defer cancel()
	started := time.Now()

	_, err := source.Access(request)
	waited := time.Since(started)
	time.Sleep(4 * time.Second)
	synctest.Wait()

	if !errors.Is(err, context.DeadlineExceeded) {
		t.Errorf("error = %v, want the end of the request context", err)
	}
	if waited != time.Second {
		t.Errorf("request ended after %v, want 1s", waited)
	}
	assertStored(t, file, "access-2", "refresh-2")
}

func rejectedRefresh(t *testing.T) {
	source, file, login := sourceRejectedByGarmin(t)

	_, err := source.Access(context.Background())

	if !errors.Is(err, garmin.ErrLoginRequired) {
		t.Errorf("second Access error = %v, want ErrLoginRequired", err)
	}
	if !source.LoginRequired() {
		t.Error("LoginRequired() = false, want true")
	}
	assertStored(t, file, "access-1", "refresh-1")
	assertRefreshes(t, login, 1)
}

func newLoginAfterARejection(t *testing.T) {
	source, file, _ := sourceRejectedByGarmin(t)

	storeToken(t, file, newLogin())
	access, err := source.Access(context.Background())

	if err != nil {
		t.Fatalf("Access: %v", err)
	}
	if access != "access-9" {
		t.Errorf("access token = %q, want access-9", access)
	}
	if source.LoginRequired() {
		t.Error("LoginRequired() = true, want false")
	}
}

func loginDuringARefresh(t *testing.T) {
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{delay: time.Second}
	source := token.NewSource(file, login.refresh)
	refreshed := make(chan struct{})

	go func() {
		source.Access(context.Background())
		close(refreshed)
	}()
	synctest.Wait()
	storeToken(t, file, newLogin())
	<-refreshed
	access, err := source.Access(context.Background())

	if err != nil {
		t.Fatalf("Access: %v", err)
	}
	if access != "access-9" {
		t.Errorf("access token = %q, want access-9", access)
	}
	assertStored(t, file, "access-9", "refresh-9")
	assertRefreshes(t, login, 1)
}

func tokenDirectoryClosedForWriting(t *testing.T) {
	if os.Geteuid() == 0 {
		t.Skip("root writes to a read-only directory")
	}
	file := storedToken(t, tokenValidFor(30*time.Second))
	closeForWriting(t, filepath.Dir(file.Path))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)

	access, err := source.Access(context.Background())

	if err != nil {
		t.Fatalf("Access: %v", err)
	}
	if access != "access-2" {
		t.Errorf("access token = %q, want access-2", access)
	}
	assertStored(t, file, "access-1", "refresh-1")
	assertOnlyOwnerFile(t, file)
}

func tokenFileDamagedDuringARefresh(t *testing.T) {
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{delay: time.Second}
	source := token.NewSource(file, login.refresh)
	answers := make(chan string, 1)

	go func() {
		access, err := source.Access(context.Background())
		if err != nil {
			t.Errorf("Access: %v", err)
		}
		answers <- access
	}()
	synctest.Wait()
	if err := os.WriteFile(file.Path, []byte("not a token"), 0o600); err != nil {
		t.Fatalf("damage token file: %v", err)
	}

	if access := <-answers; access != "access-2" {
		t.Errorf("access token = %q, want access-2", access)
	}
	if _, err := file.Read(); !errors.Is(err, garmin.ErrLoginRequired) {
		t.Errorf("token file read error = %v, want ErrLoginRequired of the damaged file", err)
	}
	assertOnlyOwnerFile(t, file)
}

func networkError(t *testing.T) {
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{failures: []error{errNetwork}}
	source := token.NewSource(file, login.refresh)

	_, err := source.Access(context.Background())

	if !errors.Is(err, errNetwork) {
		t.Errorf("error = %v, want the network error", err)
	}
	if source.LoginRequired() {
		t.Error("LoginRequired() = true, want false")
	}
	assertStored(t, file, "access-1", "refresh-1")
}

func renew(t *testing.T) {
	file := storedToken(t, tokenValidFor(time.Hour))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)

	first, firstErr := source.Renew(context.Background(), "access-1")
	refreshesAfterFirst := login.refreshes()
	second, secondErr := source.Renew(context.Background(), "access-1")

	if firstErr != nil || secondErr != nil {
		t.Fatalf("Renew errors = %v and %v, want none", firstErr, secondErr)
	}
	if first != "access-2" || second != "access-2" {
		t.Errorf("access tokens = %q and %q, want access-2 twice", first, second)
	}
	if refreshesAfterFirst != 1 {
		t.Errorf("%d refreshes after the first Renew, want 1", refreshesAfterFirst)
	}
	assertRefreshes(t, login, 1)
}

func reject(t *testing.T) {
	file := storedToken(t, tokenValidFor(time.Hour))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)

	source.Reject("access-1")
	required := source.LoginRequired()
	_, err := source.Access(context.Background())
	storeToken(t, file, newLogin())
	afterLogin, afterLoginErr := source.Access(context.Background())

	if !required {
		t.Error("LoginRequired() = false, want true")
	}
	if !errors.Is(err, garmin.ErrLoginRequired) {
		t.Errorf("error = %v, want ErrLoginRequired", err)
	}
	if afterLoginErr != nil || afterLogin != "access-9" {
		t.Errorf("after a new login Access = %q, %v, want access-9", afterLogin, afterLoginErr)
	}
	assertRefreshes(t, login, 0)
}

func rejectAfterANewLogin(t *testing.T) {
	file := storedToken(t, tokenValidFor(time.Hour))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)

	storeToken(t, file, newLogin())
	source.Reject("access-1")
	access, err := source.Access(context.Background())

	if source.LoginRequired() {
		t.Error("LoginRequired() = true, want false")
	}
	if err != nil || access != "access-9" {
		t.Errorf("Access = %q, %v, want access-9", access, err)
	}
}

func dailyRefresh(t *testing.T) {
	file := storedToken(t, tokenValidFor(100*time.Hour))
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)
	running, stop := context.WithCancel(context.Background())
	defer stop()

	go source.Run(running)
	time.Sleep(23*time.Hour + 58*time.Minute)
	synctest.Wait()
	afterAlmostADay := login.refreshes()
	time.Sleep(4 * time.Minute)
	synctest.Wait()
	afterADay := login.refreshes()
	time.Sleep(24*time.Hour + 2*time.Minute)
	synctest.Wait()
	afterTwoDays := login.refreshes()

	if afterAlmostADay != 0 || afterADay != 1 || afterTwoDays != 2 {
		t.Errorf("refreshes after 23h58m, 24h2m, 48h4m = %d, %d, %d, want 0, 1, 2",
			afterAlmostADay, afterADay, afterTwoDays)
	}
}

func dailyRefreshAfterAnError(t *testing.T) {
	file := storedToken(t, tokenRefreshedADayAgo())
	login := &fakeRefresh{failures: []error{errNetwork}}
	source := token.NewSource(file, login.refresh)
	running, stop := context.WithCancel(context.Background())
	defer stop()

	go source.Run(running)
	time.Sleep(2 * time.Hour)
	synctest.Wait()

	attempts := login.attempts()
	if len(attempts) != 2 {
		t.Fatalf("%d refresh attempts in 2 h, want 2", len(attempts))
	}
	pause := attempts[1].Sub(attempts[0])
	if pause < time.Hour || pause > time.Hour+2*time.Minute {
		t.Errorf("next attempt %v after the failed one, want between 1h and 1h2m", pause)
	}
}

func dailyRefreshWaitsForALogin(t *testing.T) {
	file := token.File{Path: filepath.Join(t.TempDir(), "token.json")}
	login := &fakeRefresh{}
	source := token.NewSource(file, login.refresh)
	running, stop := context.WithCancel(context.Background())
	defer stop()

	go source.Run(running)
	time.Sleep(48 * time.Hour)
	synctest.Wait()
	withoutFile := login.refreshes()
	storeToken(t, file, tokenRefreshedADayAgo())
	time.Sleep(2 * time.Minute)
	synctest.Wait()

	if withoutFile != 0 {
		t.Errorf("%d refreshes without a token file, want 0", withoutFile)
	}
	assertRefreshes(t, login, 1)
}

// sourceRejectedByGarmin returns a source whose first Access ended with a refresh Garmin
// rejected.
func sourceRejectedByGarmin(t *testing.T) (*token.Source, token.File, *fakeRefresh) {
	t.Helper()
	file := storedToken(t, tokenValidFor(30*time.Second))
	login := &fakeRefresh{failures: []error{fmt.Errorf("garmin refresh: %w", garmin.ErrUnauthorized)}}
	source := token.NewSource(file, login.refresh)
	if _, err := source.Access(context.Background()); !errors.Is(err, garmin.ErrLoginRequired) {
		t.Fatalf("Access error = %v, want ErrLoginRequired", err)
	}
	return source, file, login
}

func tokenValidFor(validity time.Duration) garmin.Token {
	return garmin.Token{
		AccessToken:  "access-1",
		RefreshToken: "refresh-1",
		ClientID:     "client-1",
		ExpiresAt:    time.Now().Add(validity),
		RefreshedAt:  time.Now(),
	}
}

func tokenRefreshedADayAgo() garmin.Token {
	stale := tokenValidFor(100 * time.Hour)
	stale.RefreshedAt = time.Now().Add(-25 * time.Hour)
	return stale
}

func newLogin() garmin.Token {
	return garmin.Token{
		AccessToken:  "access-9",
		RefreshToken: "refresh-9",
		ClientID:     "client-1",
		ExpiresAt:    time.Now().Add(18 * time.Hour),
		RefreshedAt:  time.Now(),
	}
}

func storedToken(t *testing.T, stored garmin.Token) token.File {
	t.Helper()
	file := token.File{Path: filepath.Join(t.TempDir(), "token.json")}
	storeToken(t, file, stored)
	return file
}

// closeForWriting takes the write permission from directory until the end of the test, so
// t.TempDir can remove it.
func closeForWriting(t *testing.T, directory string) {
	t.Helper()
	if err := os.Chmod(directory, 0o500); err != nil {
		t.Fatalf("close token directory: %v", err)
	}
	t.Cleanup(func() { os.Chmod(directory, 0o700) })
}

// storeToken writes the file the way the login command does.
func storeToken(t *testing.T, file token.File, stored garmin.Token) {
	t.Helper()
	content, err := json.Marshal(stored)
	if err != nil {
		t.Fatalf("encode token: %v", err)
	}
	if err := os.WriteFile(file.Path, content, 0o600); err != nil {
		t.Fatalf("write token file: %v", err)
	}
}

func assertStored(t *testing.T, file token.File, access, refresh string) {
	t.Helper()
	stored, err := file.Read()
	if err != nil {
		t.Fatalf("read token file: %v", err)
	}
	if stored.AccessToken != access || stored.RefreshToken != refresh {
		t.Errorf("token file has %q, %q, want %q, %q", stored.AccessToken, stored.RefreshToken, access, refresh)
	}
}

// assertOnlyOwnerFile wants the token file readable by its owner only, and nothing else left in
// its directory.
func assertOnlyOwnerFile(t *testing.T, file token.File) {
	t.Helper()
	entries, err := os.ReadDir(filepath.Dir(file.Path))
	if err != nil {
		t.Fatalf("list token directory: %v", err)
	}
	if len(entries) != 1 || entries[0].Name() != "token.json" {
		t.Errorf("token directory has %v, want token.json only", entries)
	}
	info, err := os.Stat(file.Path)
	if err != nil {
		t.Fatalf("stat token file: %v", err)
	}
	if info.Mode().Perm() != 0o600 {
		t.Errorf("token file mode = %o, want 600", info.Mode().Perm())
	}
}

func assertRefreshes(t *testing.T, login *fakeRefresh, want int) {
	t.Helper()
	if got := login.refreshes(); got != want {
		t.Errorf("%d refreshes, want %d", got, want)
	}
}

// fakeRefresh stands for Garmin: after delay it exchanges refresh-1 for access-2 and refresh-2,
// then refresh-2 for access-3 and refresh-3, and so on; any other refresh token is an error.
// failures, when set, are the answers to the first attempts.
type fakeRefresh struct {
	delay    time.Duration
	failures []error

	mutex      sync.Mutex
	attemptsAt []time.Time
	exchanged  int
}

func (f *fakeRefresh) refresh(ctx context.Context, old garmin.Token) (garmin.Token, error) {
	attempt := f.noteAttempt()
	select {
	case <-time.After(f.delay):
	case <-ctx.Done():
		return garmin.Token{}, ctx.Err()
	}
	if attempt <= len(f.failures) {
		return garmin.Token{}, f.failures[attempt-1]
	}
	f.mutex.Lock()
	defer f.mutex.Unlock()
	if expected := fmt.Sprintf("refresh-%d", f.exchanged+1); old.RefreshToken != expected {
		return garmin.Token{}, fmt.Errorf("unexpected refresh of %q, want %q", old.RefreshToken, expected)
	}
	f.exchanged++
	return garmin.Token{
		AccessToken:  fmt.Sprintf("access-%d", f.exchanged+1),
		RefreshToken: fmt.Sprintf("refresh-%d", f.exchanged+1),
		ClientID:     old.ClientID,
		ExpiresAt:    time.Now().Add(65955 * time.Second),
		RefreshedAt:  time.Now(),
	}, nil
}

func (f *fakeRefresh) noteAttempt() int {
	f.mutex.Lock()
	defer f.mutex.Unlock()
	f.attemptsAt = append(f.attemptsAt, time.Now())
	return len(f.attemptsAt)
}

func (f *fakeRefresh) refreshes() int {
	return len(f.attempts())
}

func (f *fakeRefresh) attempts() []time.Time {
	f.mutex.Lock()
	defer f.mutex.Unlock()
	return append([]time.Time{}, f.attemptsAt...)
}
