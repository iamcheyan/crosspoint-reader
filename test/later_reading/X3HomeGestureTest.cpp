#include <cassert>
#include <cstdint>

#include "util/X3HomeGesture.h"

int main() {
  using R = X3HomeGesture::Result;
  X3HomeGesture g(800);
  assert(g.update(true, true, 100) == R::None && g.suppressesRawKey());
  assert(g.update(false, true, 899) == R::ShortTap && !g.suppressesRawKey());
  assert(g.update(true, true, 1000) == R::None);
  assert(g.update(true, true, 1800) == R::LongPress);
  assert(g.update(false, true, 1801) == R::None);
  // A key released during a stalled loop is a short tap unless a held sample
  // at the threshold was actually observed.
  assert(g.update(true, true, 1850) == R::None);
  assert(g.update(false, true, 3000) == R::ShortTap);
  assert(g.update(true, true, UINT32_MAX - 100) == R::None);
  assert(g.update(true, true, 699) == R::LongPress);
  assert(g.update(false, true, 700) == R::None);

  X3HomeGestureInput input;
  input.update(true, true, 100);
  input.update(false, true, 200);
  assert(input.wasPressed() && input.isPressed() && input.replayHeldMs() == 100);
  auto press = input.replayToken();
  input.update(false, true, 201);
  input.update(false, true, 202, false);
  assert(!input.wasPressed() && input.replayToken() == 0);
  input.acknowledgeReplay(press);
  input.update(false, true, 203);
  assert(input.wasReleased() && !input.isPressed());
  auto release = input.replayToken();
  input.acknowledgeReplay(press);  // stale outer dispatch after nested input
  assert(input.wasReleased() && input.replayToken() == release);
  input.acknowledgeReplay(release);
  input.update(false, true, 204);
  assert(!input.suppressesRawKey());

  // Multiple taps while the activity has not yet dispatched the first edge.
  input.update(true, true, 300);
  input.update(false, true, 310);
  press = input.replayToken();
  input.update(true, true, 320);
  input.update(false, true, 340);
  input.update(true, true, 350);
  input.update(false, true, 380);
  assert(input.replayToken() == press && input.wasPressed());
  input.acknowledgeReplay(press);
  input.acknowledgeReplay(input.replayToken());
  input.update(false, true, 381);
  assert(input.wasPressed() && input.replayHeldMs() == 20);
  input.acknowledgeReplay(input.replayToken());
  input.acknowledgeReplay(input.replayToken());
  input.update(false, true, 382);
  assert(input.wasPressed() && input.replayHeldMs() == 30);
  input.acknowledgeReplay(input.replayToken());
  input.acknowledgeReplay(input.replayToken());
  input.update(false, true, 383);

  // Cancel invalidates the old owner and suppresses the physical release.
  input.update(true, true, 400);
  input.cancelOwner(true);
  input.update(true, true, 1400);
  assert(!input.consumeLongPress() && input.suppressesRawKey());
  input.update(false, true, 1401);
  assert(input.suppressesRawKey() && !input.wasReleased());
  input.update(false, true, 1402);
  assert(!input.suppressesRawKey());
  input.update(true, true, 1500);
  input.update(false, true, 1510);
  press = input.replayToken();
  input.cancelOwner(false);
  input.update(true, true, 1520);
  input.update(false, true, 1530);
  input.acknowledgeReplay(press);
  assert(input.wasPressed());
  input.acknowledgeReplay(input.replayToken());
  input.disable();
  assert(input.wasReleased());
  input.acknowledgeReplay(input.replayToken());

  input.update(true, true, 1600);
  input.disable();
  input.update(false, true, 1601);
  assert(!input.wasPressed() && !input.wasReleased());
  input.update(false, true, 1602);
  input.update(true, false, 1700);
  input.update(true, true, 2600);
  input.update(false, true, 2601);
  assert(!input.suppressesRawKey() && !input.consumeLongPress());
  input.update(true, true, 2700);
  input.update(true, true, 3500);
  assert(input.consumeLongPress() && !input.consumeLongPress());
  input.update(false, true, 3501);
  assert(input.suppressesRawKey() && !input.wasReleased());

  X3HomeGestureInput stalled;
  stalled.update(true, true, 10);
  stalled.update(false, true, 1010);
  assert(stalled.wasPressed() && stalled.replayHeldMs() == 0 && !stalled.consumeLongPress());
  stalled.acknowledgeReplay(stalled.replayToken());
  assert(stalled.wasReleased());

  X3HomeGestureInput deferred;
  deferred.update(true, true, 100, false);
  deferred.update(false, true, 200, false);
  assert(deferred.wasShortTap() && !deferred.wasPressed());
  deferred.update(false, true, 201);
  assert(!deferred.wasShortTap());
  assert(deferred.wasPressed());
  const auto deferredToken = deferred.replayToken();
  deferred.update(false, true, 202, false);
  assert(!deferred.wasPressed() && deferred.replayToken() == 0);
  deferred.acknowledgeReplay(deferredToken);
  deferred.update(false, true, 203);
  assert(deferred.wasReleased());
  deferred.acknowledgeReplay(deferred.replayToken());

  // A transfer ending while held must not leak its release or long press.
  X3HomeGestureInput transfer;
  transfer.update(true, true, 100, false);
  transfer.update(true, true, 900, false);
  assert(transfer.consumeLongPress() && !transfer.wasShortTap());
  transfer.cancelOwner(true);
  transfer.disable();
  transfer.update(false, false, 901, false);
  assert(!transfer.wasShortTap() && !transfer.wasReleased() && !transfer.consumeLongPress());
}
