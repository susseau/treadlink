// Tests the directory of saved workouts: the name, files and permissions of a saved one,
// finding it by id, what an interrupted or failed save leaves, and that a save keeps the hidden
// directories of other programs.
// Cleanup: the files live in t.TempDir; the test that changes time.Local restores it.
// Run: go -C garmin-sync test ./internal/recording
package recording_test

import (
	"io/fs"
	"os"
	"path/filepath"
	"slices"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/recording"
)

const (
	workoutID        = "00ab34cd56ef7890"
	workoutDirectory = "2026-12-30T18-05-12_00ab34cd56ef7890"
)

func TestStore(t *testing.T) {
	t.Run("save and find", saveAndFind)
	t.Run("missing directory", missingDirectory)
	t.Run("leftover of an interrupted save", leftoverOfAnInterruptedSave)
	t.Run("hidden directory of another program", hiddenDirectoryOfAnotherProgram)
	t.Run("failed save leaves nothing", failedSaveLeavesNothing)
}

func saveAndFind(t *testing.T) {
	setLocalZone(t, time.FixedZone("UTC+1", 60*60))
	store := recording.Store{Dir: filepath.Join(t.TempDir(), "workouts")}
	at := time.Date(2026, 12, 30, 17, 5, 12, 0, time.UTC)

	err := store.Save(at, workoutID, map[string][]byte{
		"status.json":       []byte(`{"version":"0.1.40"}`),
		"workout-trace.csv": []byte("t_s,state\n5,running\n"),
	})

	if err != nil {
		t.Fatalf("Save: %v", err)
	}
	assertEntries(t, store.Dir, workoutDirectory)
	saved := filepath.Join(store.Dir, workoutDirectory)
	assertEntries(t, saved, "status.json", "workout-trace.csv")
	assertFile(t, filepath.Join(saved, "status.json"), `{"version":"0.1.40"}`)
	assertFile(t, filepath.Join(saved, "workout-trace.csv"), "t_s,state\n5,running\n")
	assertHas(t, store, workoutID, true)
	assertHas(t, store, "ffffffffffffffff", false)
	assertPermissions(t, store.Dir, 0o700)
	assertPermissions(t, saved, 0o700)
	assertPermissions(t, filepath.Join(saved, "status.json"), 0o600)
	assertPermissions(t, filepath.Join(saved, "workout-trace.csv"), 0o600)
}

func missingDirectory(t *testing.T) {
	store := recording.Store{Dir: filepath.Join(t.TempDir(), "workouts")}

	assertHas(t, store, workoutID, false)
}

func leftoverOfAnInterruptedSave(t *testing.T) {
	store := recording.Store{Dir: t.TempDir()}
	leftover := filepath.Join(store.Dir, ".saving-2026-12-30T17-55-12_00ab34cd56ef7890")
	if err := os.Mkdir(leftover, 0o700); err != nil {
		t.Fatalf("create leftover: %v", err)
	}
	if err := os.WriteFile(filepath.Join(leftover, "status.json"), []byte("{"), 0o600); err != nil {
		t.Fatalf("write leftover: %v", err)
	}
	assertHas(t, store, workoutID, false)

	err := store.Save(evening(), workoutID, map[string][]byte{"status.json": []byte("{}")})

	if err != nil {
		t.Fatalf("Save: %v", err)
	}
	assertHas(t, store, workoutID, true)
	assertEntries(t, store.Dir, workoutDirectory)
}

func hiddenDirectoryOfAnotherProgram(t *testing.T) {
	store := recording.Store{Dir: t.TempDir()}
	foreign := filepath.Join(store.Dir, ".stversions")
	if err := os.Mkdir(foreign, 0o700); err != nil {
		t.Fatalf("create hidden directory: %v", err)
	}
	if err := os.WriteFile(filepath.Join(foreign, "notes.txt"), []byte("keep"), 0o600); err != nil {
		t.Fatalf("write hidden file: %v", err)
	}

	err := store.Save(evening(), workoutID, map[string][]byte{"status.json": []byte("{}")})

	if err != nil {
		t.Fatalf("Save: %v", err)
	}
	assertEntries(t, store.Dir, ".stversions", workoutDirectory)
	assertFile(t, filepath.Join(foreign, "notes.txt"), "keep")
}

func failedSaveLeavesNothing(t *testing.T) {
	store := recording.Store{Dir: t.TempDir()}

	err := store.Save(evening(), workoutID, map[string][]byte{"brak/plik.json": []byte("{}")})

	if err == nil {
		t.Error("Save returned no error")
	}
	assertHas(t, store, workoutID, false)
	assertEntries(t, store.Dir)
}

// evening is a local time, so the directory name is the same in every time zone.
func evening() time.Time {
	return time.Date(2026, 12, 30, 18, 5, 12, 0, time.Local)
}

func setLocalZone(t *testing.T, zone *time.Location) {
	t.Helper()
	previous := time.Local
	t.Cleanup(func() { time.Local = previous })
	time.Local = zone
}

func assertHas(t *testing.T, store recording.Store, id string, want bool) {
	t.Helper()
	got, err := store.Has(id)
	if err != nil {
		t.Fatalf("Has(%q): %v", id, err)
	}
	if got != want {
		t.Errorf("Has(%q) = %t, want %t", id, got, want)
	}
}

// assertEntries compares all names in dir, also the hidden ones, with want in sorted order.
func assertEntries(t *testing.T, dir string, want ...string) {
	t.Helper()
	entries, err := os.ReadDir(dir)
	if err != nil {
		t.Fatalf("read directory: %v", err)
	}
	got := []string{}
	for _, entry := range entries {
		got = append(got, entry.Name())
	}
	if !slices.Equal(got, want) {
		t.Errorf("%s has %q, want %q", dir, got, want)
	}
}

func assertFile(t *testing.T, path, want string) {
	t.Helper()
	content, err := os.ReadFile(path)
	if err != nil {
		t.Fatalf("read saved file: %v", err)
	}
	if string(content) != want {
		t.Errorf("%s = %q, want %q", path, content, want)
	}
}

func assertPermissions(t *testing.T, path string, want fs.FileMode) {
	t.Helper()
	info, err := os.Stat(path)
	if err != nil {
		t.Fatalf("read permissions: %v", err)
	}
	if got := info.Mode().Perm(); got != want {
		t.Errorf("%s has permissions %o, want %o", path, got, want)
	}
}
