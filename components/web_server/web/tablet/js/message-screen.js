function MessageScreen({ title, detail, Icon, action, isBusy, onAction }) {
  return html`
    <main class="before-workout">
      <h2 class="message-title">${title}</h2>
      <p class="message-detail">${detail}</p>
      <${MainButton} class="main-button" Icon=${Icon} label=${action} isDisabled=${isBusy} onTap=${onAction} />
    </main>`;
}

function MainButton({ class: className, Icon, label, isDisabled, onTap }) {
  return html`
    <button type="button" class=${className} disabled=${isDisabled} onClick=${onTap}>
      <${Icon} />
      ${label}
    </button>`;
}
