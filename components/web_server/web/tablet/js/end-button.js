// How long the button waits in a phase before it goes back to its first one
const PHASE_TIME_MS = 3000;
// During the request the question stays, so that the button does not blink before the screen goes away
const END_BUTTON_LABELS = {
  ready: 'Zakończ',
  asking: 'Na pewno?',
  sending: 'Na pewno?',
  failed: 'Nie udało się',
};

// Ends the workout on the second tap. A class, because the vendored Preact comes without hooks.
class EndButton extends preact.Component {
  constructor(props) {
    super(props);
    this.state = { phase: 'ready' };
    this.handleTap = this.handleTap.bind(this);
  }

  componentWillUnmount() {
    this.isUnmounted = true;
    clearTimeout(this.returnTimer);
  }

  render(props, { phase }) {
    const isLive = phase === 'asking' || phase === 'sending';
    return html`
      <button
        type="button"
        class=${isLive ? 'end-button end-button-live' : 'end-button'}
        onClick=${this.handleTap}
      >
        <span class="end-button-square"></span>
        ${END_BUTTON_LABELS[phase]}
      </button>`;
  }

  handleTap() {
    const { phase } = this.state;
    if (phase === 'sending') return;

    if (phase === 'asking') this.endWorkout();
    else this.showForAWhile('asking');
  }

  async endWorkout() {
    clearTimeout(this.returnTimer);
    this.setState({ phase: 'sending' });
    const { ok } = await postToDevice('/api/workout/stop');
    if (this.isUnmounted) return;

    // After a successful stop the next status takes the screen away, unless the workout goes on
    this.showForAWhile(ok ? 'sending' : 'failed');
  }

  showForAWhile(phase) {
    clearTimeout(this.returnTimer);
    this.setState({ phase });
    this.returnTimer = setTimeout(() => this.setState({ phase: 'ready' }), PHASE_TIME_MS);
  }
}
