#include "ArtilleryCore.h"

#include <cmath>

namespace artillery {
namespace {

constexpr float kGravity = 0.105f;
constexpr float kWindAccel = 0.0015f;
constexpr float kSpeedBase = 2.5f;
constexpr float kSpeedPerPowder = 0.095f;

int clampInt(const int value, const int low, const int high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

int rollWind(uint32_t& rng) {
  return static_cast<int>(nextRandom(rng) % static_cast<uint32_t>(2 * kMaxWind + 1)) - kMaxWind;
}

void addPoint(Trail* trail, const float x, const float y) {
  if (trail == nullptr) return;
  const int16_t px = static_cast<int16_t>(x);
  const int16_t py = static_cast<int16_t>(y);
  if (trail->count > 0) {
    const Point& last = trail->points[trail->count - 1];
    if (last.x == px && last.y == py) return;
  }
  if (trail->count < kMaxTrailPoints) {
    trail->points[trail->count++] = Point{px, py};
  } else {
    trail->points[kMaxTrailPoints - 1] = Point{px, py};
  }
}

bool chooseCpuShot(const Game& game, Side shooter, int& outAngle, int& outPowder, uint32_t& rng) {
  if (game.difficulty == Difficulty::Easy) {
    // A loose player: a middling angle and powder, chosen without looking at
    // wind or range. It can land a hit, but rarely.
    outAngle = 15 + kAngleStep * static_cast<int>(nextRandom(rng) % 12);
    outPowder = 20 + kPowderStep * static_cast<int>(nextRandom(rng) % 15);
    return true;
  }

  int bestHitAngle = kDefaultAngle;
  int bestHitPowder = kDefaultPowder;
  int bestHitDistance = 1000000;
  bool foundHit = false;

  int fallbackAngle = kDefaultAngle;
  int fallbackPowder = kDefaultPowder;
  int fallbackDistance = 1000000;

  const Side target = otherSide(shooter);
  const int targetCenter = castleX(target) + kCastleWidth / 2;
  for (int angle = kMinAngle; angle <= kMaxAngle; angle += kAngleStep) {
    for (int powder = kMinPowder; powder <= kMaxPowder; powder += kPowderStep) {
      const ShotInfo info = simulate(game, shooter, angle, powder, nullptr);
      int distance = static_cast<int>(info.impactX) - targetCenter;
      if (distance < 0) distance = -distance;
      if (info.hit) {
        if (!foundHit || distance < bestHitDistance) {
          foundHit = true;
          bestHitDistance = distance;
          bestHitAngle = angle;
          bestHitPowder = powder;
        }
      } else if (distance < fallbackDistance) {
        fallbackDistance = distance;
        fallbackAngle = angle;
        fallbackPowder = powder;
      }
    }
  }

  int chosenAngle = foundHit ? bestHitAngle : fallbackAngle;
  int chosenPowder = foundHit ? bestHitPowder : fallbackPowder;

  if (game.difficulty == Difficulty::Normal) {
    // Starts from the exact answer, then adds a visible error of up to two
    // steps either way. It lands somewhat less than half the time.
    const int angleOffset = (static_cast<int>(nextRandom(rng) % 5) - 2) * kAngleStep;
    const int powderOffset = (static_cast<int>(nextRandom(rng) % 5) - 2) * kPowderStep;
    chosenAngle = clampInt(chosenAngle + angleOffset, kMinAngle, kMaxAngle);
    chosenPowder = clampInt(chosenPowder + powderOffset, kMinPowder, kMaxPowder);
  }

  outAngle = chosenAngle;
  outPowder = chosenPowder;
  return true;
}

}  // namespace

uint32_t nextRandom(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

const Trail* trailAt(const Game& game, int index) {
  if (index < 0 || index >= static_cast<int>(game.trailCount)) return nullptr;
  const int oldest = (static_cast<int>(game.trailNext) - static_cast<int>(game.trailCount) + kMaxTrails) % kMaxTrails;
  return &game.trails[(oldest + index) % kMaxTrails];
}

void start(Game& game, Mode mode, Difficulty difficulty, uint32_t seed) {
  // Set every live field rather than assigning Game{}: the trails make Game
  // about six kilobytes, and a temporary that size would land on the loop's
  // stack on the X4. Trail points beyond `count` are never read, so the ring
  // only needs its counters and side cleared.
  game.mode = mode;
  game.difficulty = difficulty;
  game.turn = Side::Left;
  game.lastShooter = Side::Left;
  game.winner = Side::Left;
  game.lastShot = ShotResult::None;
  game.over = false;
  game.windChanged = false;
  game.wind = 0;
  game.angle[0] = kDefaultAngle;
  game.angle[1] = kDefaultAngle;
  game.powder[0] = kDefaultPowder;
  game.powder[1] = kDefaultPowder;
  game.hp[0] = kCastleHp;
  game.hp[1] = kCastleHp;
  game.shots[0] = 0;
  game.shots[1] = 0;
  game.hits[0] = 0;
  game.hits[1] = 0;
  game.rng = seed != 0 ? seed : 0x9E3779B9u;
  game.trailCount = 0;
  game.trailNext = 0;
  for (int i = 0; i < kMaxTrails; ++i) {
    game.trails[i].count = 0;
    game.trails[i].side = 0;
    game.trails[i].reserved = 0;
  }
  game.wind = static_cast<int8_t>(rollWind(game.rng));
}

bool isCpuTurn(const Game& game) {
  return !game.over && game.mode == Mode::Solo && game.turn == Side::Right;
}

bool canAct(const Game& game) { return !game.over && !isCpuTurn(game); }

bool adjustAngle(Game& game, int steps) {
  if (!canAct(game) || steps == 0) return false;
  const int i = sideIndex(game.turn);
  const int next = clampInt(static_cast<int>(game.angle[i]) + steps * kAngleStep, kMinAngle, kMaxAngle);
  if (next == game.angle[i]) return false;
  game.angle[i] = static_cast<int8_t>(next);
  return true;
}

bool adjustPowder(Game& game, int steps) {
  if (!canAct(game) || steps == 0) return false;
  const int i = sideIndex(game.turn);
  const int next = clampInt(static_cast<int>(game.powder[i]) + steps * kPowderStep, kMinPowder, kMaxPowder);
  if (next == game.powder[i]) return false;
  game.powder[i] = static_cast<int8_t>(next);
  return true;
}

ShotInfo simulate(const Game& game, Side shooter, int angle, int powder, Trail* trail) {
  ShotInfo info;
  if (trail != nullptr) {
    trail->count = 0;
    trail->side = static_cast<uint8_t>(shooter);
    trail->reserved = 0;
  }

  const Side target = otherSide(shooter);
  const int enemyX = castleX(target);
  const int direction = shooter == Side::Left ? 1 : -1;

  const float speed = kSpeedBase + kSpeedPerPowder * static_cast<float>(powder);
  const float radians = static_cast<float>(angle) * 3.14159265358979323846f / 180.0f;
  float vx = static_cast<float>(direction) * speed * std::cos(radians);
  float vy = -speed * std::sin(radians);
  float x = static_cast<float>(muzzleX(shooter));
  float y = static_cast<float>(kMuzzleY);
  addPoint(trail, x, y);

  for (int step = 1; step <= kMaxShotSteps; ++step) {
    x += vx;
    y += vy;
    vy += kGravity;
    vx += static_cast<float>(game.wind) * kWindAccel;
    info.steps = static_cast<uint16_t>(step);

    if (x >= static_cast<float>(enemyX) && x <= static_cast<float>(enemyX + kCastleWidth) &&
        y >= static_cast<float>(kCastleTop)) {
      info.hit = true;
      info.impactX = static_cast<int16_t>(x);
      info.impactY = static_cast<int16_t>(y > static_cast<float>(kGroundY) ? kGroundY : y);
      addPoint(trail, x, info.impactY);
      return info;
    }

    if (y >= static_cast<float>(kGroundY)) {
      info.impactX = static_cast<int16_t>(x);
      info.impactY = kGroundY;
      addPoint(trail, x, kGroundY);
      return info;
    }

    if ((step & 1) == 0) addPoint(trail, x, y);

    if (x < -80.0f || x > static_cast<float>(kWorldWidth + 80)) {
      info.offField = true;
      info.impactX = static_cast<int16_t>(x);
      info.impactY = static_cast<int16_t>(y);
      addPoint(trail, x, y);
      return info;
    }
  }

  info.offField = true;
  info.impactX = static_cast<int16_t>(x);
  info.impactY = static_cast<int16_t>(y);
  addPoint(trail, x, y);
  return info;
}

bool fire(Game& game) {
  if (game.over) return false;

  const Side shooter = game.turn;
  const int i = sideIndex(shooter);
  const Side target = otherSide(shooter);
  const int targetIndex = sideIndex(target);

  Trail* trail = &game.trails[game.trailNext];
  const ShotInfo info = simulate(game, shooter, game.angle[i], game.powder[i], trail);
  game.trailNext = static_cast<uint8_t>((game.trailNext + 1) % kMaxTrails);
  if (game.trailCount < kMaxTrails) ++game.trailCount;

  ++game.shots[i];
  game.lastShooter = shooter;
  game.windChanged = false;

  if (info.hit) {
    ++game.hits[i];
    if (game.hp[targetIndex] > 0) --game.hp[targetIndex];
    if (game.hp[targetIndex] == 0) {
      game.over = true;
      game.winner = shooter;
      game.lastShot = ShotResult::CastleDestroyed;
      return true;
    }
    game.lastShot = ShotResult::CastleHit;
  } else {
    game.lastShot = info.offField ? ShotResult::MissOut : ShotResult::MissGround;
  }

  // Wind only moves at the start of a new turn. It never changes in flight and
  // never between the two players' settings within a turn.
  game.turn = target;
  if (nextRandom(game.rng) % 4 == 0) {
    const int nextWind = rollWind(game.rng);
    if (nextWind != game.wind) {
      game.wind = static_cast<int8_t>(nextWind);
      game.windChanged = true;
    }
  }
  return true;
}

bool takeCpuShot(Game& game) {
  if (!isCpuTurn(game)) return false;
  int angle = game.angle[sideIndex(Side::Right)];
  int powder = game.powder[sideIndex(Side::Right)];
  chooseCpuShot(game, Side::Right, angle, powder, game.rng);
  game.angle[sideIndex(Side::Right)] = static_cast<int8_t>(angle);
  game.powder[sideIndex(Side::Right)] = static_cast<int8_t>(powder);
  return fire(game);
}

}  // namespace artillery
