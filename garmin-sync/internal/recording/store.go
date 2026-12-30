// Package recording saves every finished TreadLink workout in its own directory.
package recording

import (
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const (
	// A colon is not allowed in file names on Windows, which may read the NAS
	directoryTime = "2006-01-02T15-04-05"
	// Names only the directories of this service: other programs may keep hidden ones here
	temporaryPrefix = ".saving-"
)

// Store is the directory with one directory per saved workout.
type Store struct {
	Dir string
}

// Has tells whether the workout id is saved completely.
func (s Store) Has(id string) (bool, error) {
	entries, err := os.ReadDir(s.Dir)
	if errors.Is(err, fs.ErrNotExist) {
		return false, nil
	}
	if err != nil {
		return false, fmt.Errorf("read saved workouts: %w", err)
	}
	for _, entry := range entries {
		isHidden := strings.HasPrefix(entry.Name(), ".")
		if !isHidden && strings.HasSuffix(entry.Name(), "_"+id) {
			return true, nil
		}
	}
	return false, nil
}

// Save writes the files under a hidden name and renames their directory at the end, so an
// interrupted save never looks complete.
func (s Store) Save(at time.Time, id string, files map[string][]byte) error {
	if err := os.MkdirAll(s.Dir, 0o700); err != nil {
		return fmt.Errorf("create directory of workouts: %w", err)
	}
	if err := s.removeLeftovers(); err != nil {
		return err
	}
	name := at.Local().Format(directoryTime) + "_" + id
	temporaryPath := filepath.Join(s.Dir, temporaryPrefix+name)
	// After a rename nothing is left under this name
	defer os.RemoveAll(temporaryPath)
	if err := writeDirectory(temporaryPath, files); err != nil {
		return fmt.Errorf("save workout %s: %w", id, err)
	}
	if err := os.Rename(temporaryPath, filepath.Join(s.Dir, name)); err != nil {
		return fmt.Errorf("save workout %s: %w", id, err)
	}
	return nil
}

func (s Store) removeLeftovers() error {
	entries, err := os.ReadDir(s.Dir)
	if err != nil {
		return fmt.Errorf("read saved workouts: %w", err)
	}
	for _, entry := range entries {
		if !isTemporary(entry) {
			continue
		}
		if err := os.RemoveAll(filepath.Join(s.Dir, entry.Name())); err != nil {
			return fmt.Errorf("remove interrupted save: %w", err)
		}
	}
	return nil
}

func isTemporary(entry fs.DirEntry) bool {
	return entry.IsDir() && strings.HasPrefix(entry.Name(), temporaryPrefix)
}

func writeDirectory(path string, files map[string][]byte) error {
	if err := os.Mkdir(path, 0o700); err != nil {
		return err
	}
	for name, content := range files {
		if err := writeFile(filepath.Join(path, name), content); err != nil {
			return err
		}
	}
	return nil
}

func writeFile(path string, content []byte) error {
	file, err := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0o600)
	if err != nil {
		return err
	}
	_, err = file.Write(content)
	if err == nil {
		err = file.Sync()
	}
	if closeErr := file.Close(); err == nil {
		err = closeErr
	}
	return err
}
