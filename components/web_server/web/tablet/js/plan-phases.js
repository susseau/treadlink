// The steps in the order of the run, with each group repeated
function flatSteps(items) {
  return items.flatMap((item) =>
    (isStepGroup(item) ? Array(item.repeat).fill(item.steps).flat() : [item]));
}

function planDurationS(items) {
  return flatSteps(items).reduce((sum, step) => sum + step.duration_s, 0);
}
