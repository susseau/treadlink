// The script in the head of tablet.html reads the choice under the same key
const THEME_STORAGE_KEY = 'treadlink-tablet-theme';

function currentTheme() {
  return document.documentElement.dataset.theme;
}

function toggleTheme() {
  const theme = currentTheme() === 'dark' ? 'light' : 'dark';
  document.documentElement.dataset.theme = theme;
  saveTheme(theme);
}

function saveTheme(theme) {
  try {
    localStorage.setItem(THEME_STORAGE_KEY, theme);
  } catch (error) {
    // Blocked or full storage only costs the choice after a reload; the switch works on without it
    console.warn('Tablet theme not saved', error);
  }
}
