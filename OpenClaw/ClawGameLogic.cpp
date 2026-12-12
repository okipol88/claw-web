#include "ClawGameLogic.h"
#include "ThrowTuning.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "Engine/Scene/SceneNodes.h"
#endif
#include "Engine/Actor/Components/AnimationComponent.h"
#include "Engine/Actor/Components/Animation.h"
#include "ClawHumanView.h"
#include "ClawGameApp.h"
#include "Engine/Events/EventMgr.h"
#include "Engine/Events/Events.h"
#include "ClawEvents.h"
#include "Engine/Actor/Components/EnemyAI/EnemyAIComponent.h"

#include "Engine/Actor/Components/PhysicsComponent.h"
#include "Engine/Actor/Components/RenderComponent.h"
#include "Engine/Actor/Components/ControllableComponent.h"
#include "Engine/Actor/Components/ControllerComponents/LifeComponent.h"
#include "Engine/Actor/Components/ControllerComponents/HealthComponent.h"
#include "Engine/Actor/Components/ControllerComponents/ScoreComponent.h"
#include "Engine/Actor/Components/ControllerComponents/AmmoComponent.h"
#include "Engine/Actor/Components/PositionComponent.h"
#include "Engine/Physics/ClawPhysics.h"
#include "Engine/GameApp/GameSaves.h"

namespace
{
double ThrowSpeed(bool keg, unsigned charge)
{
    double maximum = ThrowTuning::MaxMultiplier;
#ifdef __EMSCRIPTEN__
    maximum = EM_ASM_DOUBLE({ return window.throwLab ? window.throwLab.maximum : $0; }, maximum);
#endif
    return ThrowTuning::LaunchSpeed(keg, charge, maximum);
}
constexpr uint32 kLiftMs = 150;
constexpr uint32 kWindupMs = 150;

// Read the ANI directly. Advancing the normal animation component fires
// AI loop callbacks that can put a suspended officer back into patrol.
void DrawCarryFrame(const StrongActorPtr& actor, bool flying, uint32 elapsed)
{
    auto* anim = actor->GetRawComponent<AnimationComponent>();
    auto* render = actor->GetRawComponent<ActorRenderComponent>();
    if (!anim || !render) return;
    auto clip = anim->FindAnimation(flying ? "thrown" : "lifted2");
    if (!clip && !flying) clip = anim->FindAnimation("lifted");
    if (!clip) return;
    uint32 cycle = 0;
    for (const auto& frame : clip->GetAnimFrames()) cycle += frame.duration;
    if (cycle) elapsed %= cycle;
    for (const auto& frame : clip->GetAnimFrames())
    {
        if (!cycle || elapsed < frame.duration)
        {
            render->SetImage(frame.imageName);
            break;
        }
        elapsed -= frame.duration;
    }
}

void ClearKnockdown(const StrongActorPtr& actor)
{
    auto* render = actor->GetRawComponent<ActorRenderComponent>();
    if (!render) return;
    render->SetKnockdown(0, 0);
    // Resume the normal hit reaction that was suspended at impact.
    auto* anim = actor->GetRawComponent<AnimationComponent>();
    if (anim && anim->GetCurrentAnimation())
        render->SetImage(anim->GetCurrentAnimation()->GetCurrentAnimationFrame()->imageName);
}

// Grip midpoint in pixels relative to the actor origin, facing right.
// Offsets include the PID pivot. The tail and feather are outside the grip.
Point Grip(uint32 image)
{
    switch (image)
    {
        case 42: return Point(20, 1);
        case 44: return Point(-15, -47);
        case 46: return Point(-7, -50);
        case 47: return Point(-9, -49);
        case 48: return Point(-9, -48);
        case 49: return Point(-7, -49);
        default: return Point(-10, -48); // raised, frame 43
    }
}
}

ClawGameLogic::ClawGameLogic()
{
    RegisterAllDelegates();
}

ClawGameLogic::~ClawGameLogic()
{
    RemoveAllDelegates();
}

void ClawGameLogic::VMoveActor(const uint32_t actorId, Point newPosition)
{

}

void ClawGameLogic::VChangeState(GameState newState)
{
    if (m_GameState == GameState_IngameRunning && newState != m_GameState)
    {
        EndGrab(false);
        for (const auto& flight : m_Throws)
        {
            if (auto actor = VGetActor(flight.actor).lock())
            {
                if (flight.phase != ThrowPhase::Flying) ClearKnockdown(actor);
                actor->SetCarriedOrThrown(false);
                actor->GetPhysicsComponent()->RestoreGravityScale();
            }
        }
        m_Throws.clear();
#ifdef __EMSCRIPTEN__
        EM_ASM({ if (window.throwLab) window.throwLab.reset(); });
#endif
    }
    BaseGameLogic::VChangeState(newState);
}

void ClawGameLogic::BeginGrab(uint32 playerId)
{
    auto player = VGetActor(playerId).lock();
    if (!player || !IsRunning() || m_GameState != GameState_IngameRunning || m_Held) return;
    auto* claw = player->GetRawComponent<ClawControllableComponent>();
    if (!claw || !claw->CanGrabObject() || !player->GetPhysicsComponent()->IsOnGround()) return;

    Point origin = player->GetPositionComponent()->GetPosition();
    bool left = player->GetPhysicsComponent()->GetDirection() == Direction_Left;
    const SDL_Rect enemyReach = {int(origin.x) - (left ? 66 : 8), int(origin.y) - 25, 74, 62};
    // A keg can be picked up from either side or while standing on it.
    // Grow the player's body instead of measuring from its center.
    constexpr int kegReachX = 64;
    constexpr int kegReachY = 24;
    SDL_Rect kegReach = m_pPhysics->VGetAABB(playerId, true);
    kegReach.x -= kegReachX;
    kegReach.y -= kegReachY;
    kegReach.w += 2 * kegReachX;
    kegReach.h += 2 * kegReachY;
    SDL_Rect searchArea;
    SDL_UnionRect(&enemyReach, &kegReach, &searchArea);

    double nearest = DBL_MAX;
    for (uint32 id : m_pPhysics->VGetGrabTargets(searchArea))
    {
        auto actor = VGetActor(id).lock();
        if (!actor || actor->IsCarriedOrThrown()) continue;
        auto* health = actor->GetRawComponent<HealthComponent>();
        if (!health || health->GetHealth() <= 0) continue;

        const auto type = actor->GetPhysicsComponent()->GetFixtureType();
        if (type == FixtureType_Crate) continue; // impact only
        const bool isKeg = type == FixtureType_PowderKeg;
        const SDL_Rect targetBounds = m_pPhysics->VGetAABB(id, true);
        if (!SDL_HasIntersection(&targetBounds, isKeg ? &kegReach : &enemyReach)) continue;
        auto* enemy = actor->GetRawComponent<EnemyAIComponent>();
        if (!isKeg && (!enemy || !enemy->CanBeLifted())) continue;

        Point pos = actor->GetPositionComponent()->GetPosition();
        double dx = pos.x - origin.x, dy = pos.y - origin.y;
        double distance = dx * dx + dy * dy;
        if ((!isKeg && (left ? -dx : dx) < -8) || distance >= nearest) continue;
        if (distance > 0.01 && m_pPhysics->VRayCast(origin, pos, CollisionFlag_Solid).foundIntersection) continue;
        nearest = distance;
        m_Held = id;
    }
    if (!m_Held) return;
    auto held = VGetActor(m_Held).lock();
    m_Grabber = playerId;
    m_CarryMs = m_ChargeTicks = m_ChargeMs = m_LiftMs = m_WindupMs = 0;
    m_ReleaseQueued = false;
    m_GrabOrigin = origin;
    const auto body = m_pPhysics->VGetAABB(playerId, true);
    const auto target = m_pPhysics->VGetAABB(m_Held, true);
#ifdef __EMSCRIPTEN__
    // Deactivated Box2D fixtures have no live broad-phase proxy while carried.
    m_GripBounds = target;
    m_GripBounds.x -= int(held->GetPositionComponent()->GetPosition().x);
    m_GripBounds.y -= int(held->GetPositionComponent()->GetPosition().y);
#endif
    m_SettlingFromKeg = held->GetPhysicsComponent()->GetFixtureType() == FixtureType_PowderKeg &&
        abs(body.y + body.h - target.y) <= 8 &&
        body.x < target.x + target.w && body.x + body.w > target.x;
    claw->BeginCarryingObject();
    held->SetCarriedOrThrown(true);
    DrawCarryFrame(held, false, 0);
    m_pPhysics->VDeactivate(m_Held);
    m_pPhysics->SetVelocity(m_Held, Point(0, 0));
    PositionHeldActor(player, held);
}

void ClawGameLogic::PositionHeldActor(const StrongActorPtr& player, const StrongActorPtr& held)
{
    Point pos = player->GetPositionComponent()->GetPosition();
    const bool left = player->GetPhysicsComponent()->GetDirection() == Direction_Left;
    const bool keg = held->GetPhysicsComponent()->GetFixtureType() == FixtureType_PowderKeg;
    auto* anim = player->GetRawComponent<AnimationComponent>();
    const auto frame = anim->GetCurrentAnimation()->GetCurrentAnimationFrame()->imageId;
    auto grip = Grip(frame);
    const int lean = frame == 44 ? ThrowTuning::ExtraLean(m_ChargeMs) : 0;
    player->GetRawComponent<ActorRenderComponent>()->SetUpperBodyLean(lean);
    grip.x -= lean;
    if (auto* render = held->GetRawComponent<ActorRenderComponent>())
        render->SetMirrored(left);
    pos.x += left ? -grip.x : grip.x;
    // The keg rests on its rim. Support the enemy under the torso, with
    // room for the plume to hang below the hands as the legs kick.
    pos.y += grip.y - (keg ? 18 : 12);
    m_pPhysics->VSetPosition(held->GetGUID(), pos);
    held->GetPositionComponent()->SetPosition(pos);
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(held->GetGUID(), pos)));
}

void ClawGameLogic::EndGrab(bool launch)
{
    if (!launch) ReleaseHeld(Release::Cancel);
    else if (m_Held) m_ReleaseQueued = true;
}

void ClawGameLogic::ReleaseHeld(Release reason)
{
    if (!m_Held) return;
    auto held = VGetActor(m_Held).lock();
    auto player = VGetActor(m_Grabber).lock();
    const uint32 id = m_Held;
    m_Held = INVALID_ACTOR_ID;
    auto* health = held ? held->GetRawComponent<HealthComponent>() : nullptr;
    auto* claw = player ? player->GetRawComponent<ClawControllableComponent>() : nullptr;
    const bool targetAlive = health && health->GetHealth() > 0;
    const bool launch = reason == Release::Toss && targetAlive && claw && claw->CanGrabObject();
    m_ReleaseQueued = false;
    const auto chargeMs = m_ChargeMs;
    m_ChargeMs = 0;
    if (claw)
    {
        player->GetRawComponent<ActorRenderComponent>()->SetUpperBodyLean(0);
        claw->EndCarryingObject(launch);
    }
    if (!held) return;
    held->SetCarriedOrThrown(targetAlive && (launch || reason == Release::Drop));
    if (!targetAlive) return;
    m_pPhysics->VActivate(id);
    if (!launch && reason != Release::Drop) return;

    DrawCarryFrame(held, true, 0);
    m_Throws.push_back({id, m_Grabber, held->GetPositionComponent()->GetPosition().x, !launch});
    const bool left = player->GetPhysicsComponent()->GetDirection() == Direction_Left;
    const bool isKeg = held->GetPhysicsComponent()->GetFixtureType() == FixtureType_PowderKeg;
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.throwLab) window.throwLab.release($0,$1,$2,$3); },
           id, m_Throws.back().releaseX, chargeMs, int(launch));
#endif
    if (!launch)
    {
        // Detach without a throw impulse. Keep AI suspended until impact.
        const Point velocity = player->GetPhysicsComponent()->GetVelocity();
        held->GetPhysicsComponent()->RestoreGravityScale();
        m_pPhysics->SetVelocity(id, Point(velocity.x * 0.85, (std::max)(0.0, velocity.y)));
        return;
    }
    const double horizontalSpeed = ThrowSpeed(isKeg, chargeMs);
    m_pPhysics->VSetGravityScale(id, ThrowTuning::GravityScale(isKeg));
    m_pPhysics->SetVelocity(id, Point(left ? -horizontalSpeed : horizontalSpeed,
                                     -ThrowTuning::Lift(isKeg)));
}

void ClawGameLogic::UpdateThrows(uint32 msDiff)
{
    // Health callbacks may remove bodies. Query IDs first and defer new
    // flights so the active vector and its iterators stay valid.
    std::vector<Throw> secondary;
    for (auto it = m_Throws.begin(); it != m_Throws.end(); )
    {
        auto actor = VGetActor(it->actor).lock();
        auto* health = actor ? actor->GetRawComponent<HealthComponent>() : nullptr;
        if (!health || health->GetHealth() <= 0)
        {
            if (actor)
            {
                if (it->phase != ThrowPhase::Flying) ClearKnockdown(actor);
                actor->SetCarriedOrThrown(false);
            }
            it = m_Throws.erase(it);
            continue;
        }
        it->elapsed += msDiff;
        DrawCarryFrame(actor, true, it->elapsed);
        if (it->phase == ThrowPhase::Flying)
        {
            SDL_Rect area = m_pPhysics->VGetAABB(it->actor, true);
            bool hit = m_pPhysics->VHasSolidContact(it->actor);
            const auto impact = actor->GetPositionComponent()->GetPosition();
            const int damage = it->dropped ? 1 : ThrowTuning::ImpactDamage(fabs(impact.x - it->releaseX));
            const bool keg = actor->GetPhysicsComponent()->GetFixtureType() == FixtureType_PowderKeg;
            for (auto targetId : m_pPhysics->VGetGrabTargets(area))
            {
                if (targetId == it->actor) continue;
                auto target = VGetActor(targetId).lock();
                if (!target || target->IsCarriedOrThrown()) continue;
                auto* victim = target->GetRawComponent<HealthComponent>();
                if (!victim || victim->GetHealth() <= 0) continue;
                const auto type = target->GetPhysicsComponent()->GetFixtureType();
                const auto targetPos = target->GetPositionComponent()->GetPosition();
                if (type == FixtureType_Crate || type == FixtureType_PowderKeg)
                {
                    if (it->dropped) continue;
                    // Let the normal death observers handle debris, loot and
                    // explosions. An enemy can pass through several crates.
                    victim->AddHealth(-victim->GetHealth(), DamageType_None, targetPos, it->source);
                    if (keg || type == FixtureType_PowderKeg) hit = true;
                    continue;
                }
                auto* enemy = target->GetRawComponent<EnemyAIComponent>();
                if (!enemy || !enemy->CanBeLifted()) continue;
                const int before = victim->GetHealth();
                victim->AddHealth(-damage, DamageType_None, targetPos, it->source);
                hit = true;
                if (!it->dropped && victim->GetHealth() > 0 && victim->GetHealth() < before)
                {
                    target->SetCarriedOrThrown(true);
                    DrawCarryFrame(target, true, 0);
                    const double dx = targetPos.x - impact.x;
                    const double speed = ThrowTuning::RecoilSpeed(dx ? dx : impact.x - it->releaseX, damage);
                    m_pPhysics->VSetGravityScale(targetId, 2.7f);
                    m_pPhysics->SetVelocity(targetId, Point(speed, -5.2));
                    secondary.push_back({targetId, it->source, targetPos.x, false, 0,
                                         ThrowPhase::FallingAfterHit});
                }
            }
            if (!hit) { ++it; continue; }

            actor->GetPhysicsComponent()->RestoreGravityScale();
            health->AddHealth(keg ? -1 : -damage, DamageType_None, impact, it->source);
#ifdef __EMSCRIPTEN__
            EM_ASM({ if (window.throwLab) window.throwLab.land($0,$1,$2,$3); },
                   it->actor, fabs(impact.x - it->releaseX), keg ? 0 : damage, health->GetHealth());
#endif
            if (keg || health->GetHealth() <= 0)
            {
                actor->SetCarriedOrThrown(false);
                it = m_Throws.erase(it);
                continue;
            }
            // Hide the standing hit reaction until recovery.
            it->phase = ThrowPhase::FallingAfterHit;
            DrawCarryFrame(actor, true, it->elapsed);
        }

        // A wall or another enemy can stop a throw in midair. Only
        // count time on supporting ground, and never apply damage twice.
        if (!m_pPhysics->VHasSolidContact(it->actor, true))
        {
            if (auto* render = actor->GetRawComponent<ActorRenderComponent>())
                render->SetKnockdown(0, 0);
            it->phase = ThrowPhase::FallingAfterHit;
        }
        else
        {
            if (it->phase == ThrowPhase::FallingAfterHit)
            {
                actor->GetPhysicsComponent()->RestoreGravityScale();
                it->elapsed = 0;
                it->phase = ThrowPhase::KnockedDown;
                m_pPhysics->SetVelocity(it->actor, Point(0, 0));
            }
            if (it->elapsed >= ThrowTuning::KnockdownMs)
            {
                ClearKnockdown(actor);
                actor->SetCarriedOrThrown(false);
                it = m_Throws.erase(it);
                continue;
            }
            if (auto* render = actor->GetRawComponent<ActorRenderComponent>())
                render->SetKnockdown(int(actor->GetPhysicsComponent()->GetBodyHeight() / 2), it->elapsed);
        }
        ++it;
    }
    m_Throws.insert(m_Throws.end(), secondary.begin(), secondary.end());
}

void ClawGameLogic::VOnUpdate(uint32 msDiff)
{
    BaseGameLogic::VOnUpdate(msDiff);
    if (!IsRunning() || m_GameState != GameState_IngameRunning) return;
    UpdateThrows(msDiff);
    if (m_Held)
    {
        auto player = VGetActor(m_Grabber).lock();
        auto held = VGetActor(m_Held).lock();
        auto* claw = player ? player->GetRawComponent<ClawControllableComponent>() : nullptr;
        if (!claw || !held || !claw->CanGrabObject() ||
            held->GetRawComponent<HealthComponent>()->GetHealth() <= 0)
            EndGrab(false);
        else
        {
            auto physics = player->GetPhysicsComponent();
            const auto pos = player->GetPositionComponent()->GetPosition();
            // Removing the keg underfoot can briefly remove our own support.
            if (m_SettlingFromKeg && ((m_LiftMs && physics->IsOnGround()) ||
                fabs(pos.x - m_GrabOrigin.x) > 24 || pos.y - m_GrabOrigin.y > 64 ||
                physics->IsJumping()))
                m_SettlingFromKeg = false;
            if (!physics->IsOnGround() && !m_SettlingFromKeg)
            {
                ReleaseHeld(Release::Drop);
                return;
            }

            if (!m_ReleaseQueued && m_ChargeMs < ThrowTuning::FullChargeMs)
                m_ChargeMs = ThrowTuning::ChargeTime(++m_ChargeTicks,
                    g_pApp->GetGlobalOptions()->gameLogicFps);
            const bool lifting = m_LiftMs < kLiftMs;
            m_LiftMs = (std::min)(kLiftMs, m_LiftMs + msDiff);
            const bool windup = !lifting && (m_ReleaseQueued ||
                (m_ChargeMs >= 500 && fabs(physics->GetVelocity().x) < 0.1));
            claw->UpdateCarryPose(lifting, windup);
            m_CarryMs += msDiff;
            DrawCarryFrame(held, false, m_CarryMs);
            PositionHeldActor(player, held);
            if (windup && m_ReleaseQueued && m_WindupMs >= kWindupMs && physics->IsOnGround())
                ReleaseHeld(Release::Toss);
            else
                m_WindupMs = windup ? (std::min)(kWindupMs, m_WindupMs + msDiff) : 0;
        }
    }
#ifdef __EMSCRIPTEN__
    if (EM_ASM_INT({ return window.throwLab ? 1 : 0; })) ReportThrows();
#endif
}

#ifdef __EMSCRIPTEN__
void ClawGameLogic::ReportThrows()
{
    auto player = GetClawActor();
    auto camera = g_pApp->GetHumanView()->GetCamera();
    if (!player || !camera || !m_pPhysics) return;
    auto view = camera->GetCameraRect();
    auto* anim = player->GetRawComponent<AnimationComponent>();
    int frame = anim && anim->GetCurrentAnimation() ?
        anim->GetCurrentAnimation()->GetCurrentAnimationFrame()->imageId : -1;
    EM_ASM({ window.throwLab.begin($0,$1,$2,$3,$4,$5,$6); },
        view.x, view.y, view.w, view.h, frame, m_ChargeMs, ThrowTuning::FullChargeMs);

    auto targets = m_pPhysics->VGetGrabTargets(view);
    targets.push_back(player->GetGUID());
    if (m_Held) targets.push_back(m_Held);
    for (auto id : targets)
    {
        auto actor = VGetActor(id).lock();
        if (!actor || !actor->GetPhysicsComponent()) continue;
        auto pos = actor->GetPositionComponent()->GetPosition();
        auto* hp = actor->GetRawComponent<HealthComponent>();
        auto* enemy = actor->GetRawComponent<EnemyAIComponent>();
        auto* state = enemy ? enemy->GetCurrentState() : nullptr;
        bool keg = actor->GetPhysicsComponent()->GetFixtureType() == FixtureType_PowderKeg;
        const char* label = actor == player ? "Claw" : keg ? "Keg" :
            state ? state->VGetName() : enemy ? "Enemy" : "Crate";
        SDL_Rect box;
        if (id == m_Held)
        {
            label = keg ? "Held keg" : "Held enemy";
            box = m_GripBounds;
            box.x += int(pos.x);
            box.y += int(pos.y);
            bool left = player->GetPhysicsComponent()->GetDirection() == Direction_Left;
            EM_ASM({ window.throwLab.arc($0,$1,$2,$3,$4); }, pos.x, pos.y,
                (left ? -1 : 1) * ThrowSpeed(keg, m_ChargeMs) * METERS_TO_PIXELS,
                ThrowTuning::Lift(keg) * METERS_TO_PIXELS,
                9.8 * ThrowTuning::GravityScale(keg) * METERS_TO_PIXELS);
        }
        else box = m_pPhysics->VGetAABB(id, true);
        for (const auto& flight : m_Throws)
        {
            if (flight.actor != id) continue;
            label = flight.phase == ThrowPhase::KnockedDown ? "Down" :
                flight.phase == ThrowPhase::FallingAfterHit ? "Falling" : "Flying";
            break;
        }
        EM_ASM({ window.throwLab.body($0,$1,$2,$3,$4,$5,$6,UTF8ToString($7)); },
            id, pos.x, box.x, box.y, box.w, box.h, hp ? hp->GetHealth() : -1, label);
    }
}
#endif

void ClawGameLogic::VAddView(shared_ptr<IGameView> pView, uint32 actorId)
{
    BaseGameLogic::VAddView(pView, actorId);
}

bool ClawGameLogic::VLoadGameDelegate(TiXmlElement* pLevelData)
{
    return true;
}

void ClawGameLogic::RegisterAllDelegates()
{
    IEventMgr* pGlobalEventManager = IEventMgr::Get();
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::PlayerActorAssignmentDelegate), EventData_Attach_Actor::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ControlledActorStartMoveDelegate), EventData_Actor_Start_Move::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ControlledActorStartClimbDelegate), EventData_Start_Climb::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ActorFireDelegate), EventData_Actor_Fire::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ActorFireEndedDelegate), EventData_Actor_Fire_Ended::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ActorAttackDelegate), EventData_Actor_Attack::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::NewLifeDelegate), EventData_New_Life::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::TeleportActorDelegate), EventData_Teleport_Actor::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::RequestChangeAmmoTypeDelegate), EventData_Request_Change_Ammo_Type::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ModifyActorStatDelegate), EventData_Modify_Player_Stat::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::CheckpointReachedDelegate), EventData_Checkpoint_Reached::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::ClawDiedDelegate), EventData_Claw_Died::sk_EventType);
    pGlobalEventManager->VAddListener(MakeDelegate(this, &ClawGameLogic::UpdatedPowerupStatusDelegate), EventData_Updated_Powerup_Status::sk_EventType);
}

void ClawGameLogic::RemoveAllDelegates()
{
    IEventMgr* pGlobalEventManager = IEventMgr::Get();
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::PlayerActorAssignmentDelegate), EventData_Attach_Actor::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ControlledActorStartMoveDelegate), EventData_Actor_Start_Move::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ControlledActorStartClimbDelegate), EventData_Start_Climb::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ActorFireDelegate), EventData_Actor_Fire::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ActorFireEndedDelegate), EventData_Actor_Fire_Ended::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ActorAttackDelegate), EventData_Actor_Attack::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::NewLifeDelegate), EventData_New_Life::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::TeleportActorDelegate), EventData_Teleport_Actor::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::RequestChangeAmmoTypeDelegate), EventData_Request_Change_Ammo_Type::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ModifyActorStatDelegate), EventData_Modify_Player_Stat::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::CheckpointReachedDelegate), EventData_Checkpoint_Reached::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::ClawDiedDelegate), EventData_Claw_Died::sk_EventType);
    pGlobalEventManager->VRemoveListener(MakeDelegate(this, &ClawGameLogic::UpdatedPowerupStatusDelegate), EventData_Updated_Powerup_Status::sk_EventType);
}

//=====================================================================================================================
// Claw game specific delegates
//=====================================================================================================================

void ClawGameLogic::PlayerActorAssignmentDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Attach_Actor> pCastEventData = static_pointer_cast<EventData_Attach_Actor>(pEventData);

    for (const shared_ptr<IGameView>& pView : m_GameViews)
    {
        if (pView->VGetType() == GameView_Human)
        {
            shared_ptr<ClawHumanView> pHumanView = static_pointer_cast<ClawHumanView, IGameView>(pView);
            pHumanView->VSetControlledActor(pCastEventData->GetActorId());
            return;
        }
    }

    LOG_ERROR("Could not find HumanView to attach actor to!");
}

void ClawGameLogic::ControlledActorStartMoveDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Actor_Start_Move> pCastEventData = static_pointer_cast<EventData_Actor_Start_Move>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<PhysicsComponent> pPhysicsComponent = pActor->GetPhysicsComponent();
    if (!pPhysicsComponent)
    {
        return;
    }

    pPhysicsComponent->SetCurrentSpeed(pCastEventData->GetMove());
}

void ClawGameLogic::ControlledActorStartClimbDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Start_Climb> pCastEventData = static_pointer_cast<EventData_Start_Climb>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<PhysicsComponent> pPhysicsComponent = pActor->GetPhysicsComponent();
    if (!pPhysicsComponent)
    {
        return;
    }

    pPhysicsComponent->RequestClimb(pCastEventData->GetClimbMovement());
}

void ClawGameLogic::ActorFireDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Actor_Fire> pCastEventData = static_pointer_cast<EventData_Actor_Fire>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<ClawControllableComponent> pControllableComponent =
        MakeStrongPtr(pActor->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
    if (!pControllableComponent)
    {
        return;
    }

    pControllableComponent->OnFire(true);
}

void ClawGameLogic::ActorFireEndedDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Actor_Fire_Ended> pCastEventData = static_pointer_cast<EventData_Actor_Fire_Ended>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<ClawControllableComponent> pControllableComponent =
        MakeStrongPtr(pActor->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
    if (!pControllableComponent)
    {
        return;
    }

    pControllableComponent->OnFireEnded();
}


void ClawGameLogic::ActorAttackDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Actor_Attack> pCastEventData = static_pointer_cast<EventData_Actor_Attack>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<ClawControllableComponent> pControllableComponent =
        MakeStrongPtr(pActor->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name));
    if (!pControllableComponent)
    {
        return;
    }
    pControllableComponent->OnAttack();
}

void ClawGameLogic::NewLifeDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_New_Life> pCastEventData = static_pointer_cast<EventData_New_Life>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<LifeComponent> pLifeComponent = MakeStrongPtr(pActor->GetComponent<LifeComponent>(LifeComponent::g_Name));
    if (!pLifeComponent)
    {
        LOG_WARNING("Life component not present in actor: " + pActor->GetName());
        return;
    }
    pLifeComponent->AddLives(pCastEventData->GetNumNewLives());

    
}

void ClawGameLogic::TeleportActorDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Teleport_Actor> pCastEventData = static_pointer_cast<EventData_Teleport_Actor>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    m_pPhysics->VSetPosition(pCastEventData->GetActorId(), pCastEventData->GetDestination());
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
        new EventData_Move_Actor(pCastEventData->GetActorId(), pCastEventData->GetDestination())));
    pActor->GetPositionComponent()->SetPosition(pCastEventData->GetDestination());
}

void ClawGameLogic::RequestChangeAmmoTypeDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Request_Change_Ammo_Type> pCastEventData = static_pointer_cast<EventData_Request_Change_Ammo_Type>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    shared_ptr<AmmoComponent> pAmmoComponent =
        MakeStrongPtr(pActor->GetComponent<AmmoComponent>(AmmoComponent::g_Name));
    if (!pAmmoComponent)
    {
        return;
    }

    AmmoType currentAmmo = pAmmoComponent->GetActiveAmmoType();
    AmmoType newAmmoType;
    if (pCastEventData->IsReverse())
    {
        // Cycle backwards
        newAmmoType = AmmoType((currentAmmo + AmmoType_Max - 1) % AmmoType_Max);
    }
    else
    {
        // Cycle forwards
        newAmmoType = AmmoType((currentAmmo + 1) % AmmoType_Max);
    }
    pAmmoComponent->SetActiveAmmo(newAmmoType);

    shared_ptr<EventData_Updated_Ammo_Type> pEvent(new EventData_Updated_Ammo_Type(pCastEventData->GetActorId(), newAmmoType));
    IEventMgr::Get()->VTriggerEvent(pEvent);
}

void ClawGameLogic::ModifyActorStatDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Modify_Player_Stat> pCastEventData = static_pointer_cast<EventData_Modify_Player_Stat>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    if (pCastEventData->GetStatType() == PlayerStat_Score)
    {
        shared_ptr<ScoreComponent> pScoreComponent = MakeStrongPtr(pActor->GetComponent<ScoreComponent>(ScoreComponent::g_Name));
        if (!pScoreComponent)
        {
            assert(false && "Actor does not have ScoreComponent !");
            return;
        }
        if (pCastEventData->AddToExistingStat())
        {
            pScoreComponent->AddScorePoints(pCastEventData->GetStatValue());
        }
        else
        {
            pScoreComponent->SetCurrentScore(pCastEventData->GetStatValue(), true);
        }
    }
    else if (pCastEventData->GetStatType() == PlayerStat_Health)
    {
        shared_ptr<HealthComponent> pHealthComponent = MakeStrongPtr(pActor->GetComponent<HealthComponent>(HealthComponent::g_Name));
        if (!pHealthComponent)
        {
            assert(false && "Actor does not have HealthComponent !");
            return;
        }
        if (pCastEventData->AddToExistingStat())
        {
            pHealthComponent->AddHealth(pCastEventData->GetStatValue(), DamageType_None, Point(0, 0), INVALID_ACTOR_ID);
        }
        else
        {
            pHealthComponent->SetCurrentHealth(pCastEventData->GetStatValue());
        }
    }
    else if (pCastEventData->GetStatType() == PlayerStat_Lives)
    {
        shared_ptr<LifeComponent> pLifeComponent = MakeStrongPtr(pActor->GetComponent<LifeComponent>(LifeComponent::g_Name));
        if (!pLifeComponent)
        {
            assert(false && "Actor does not have LifeComponent !");
            return;
        }
        if (pCastEventData->AddToExistingStat())
        {
            pLifeComponent->AddLives(pCastEventData->GetStatValue());
        }
        else
        {
            pLifeComponent->SetCurrentLives(pCastEventData->GetStatValue());
        }
    }
    else if (pCastEventData->GetStatType() == PlayerStat_Bullets || 
        pCastEventData->GetStatType() == PlayerStat_Magic ||
        pCastEventData->GetStatType() == PlayerStat_Dynamite)
    {
        shared_ptr<AmmoComponent> pAmmoComponent =
            MakeStrongPtr(pActor->GetComponent<AmmoComponent>(AmmoComponent::g_Name));
        if (!pAmmoComponent)
        {
            assert(false && "Actor does not have AmmoComponent !");
            return;
        }

        AmmoType ammoType = AmmoType_Max;
        if (pCastEventData->GetStatType() == PlayerStat_Bullets) { ammoType = AmmoType_Pistol; }
        else if (pCastEventData->GetStatType() == PlayerStat_Magic) { ammoType = AmmoType_Magic; }
        else if (pCastEventData->GetStatType() == PlayerStat_Dynamite) { ammoType = AmmoType_Dynamite; }

        if (ammoType == AmmoType_Max)
        {
            assert(false && "Unknown player stat / ammo type !");
        }

        if (pCastEventData->AddToExistingStat())
        {
            int currentAmmoCount = pAmmoComponent->GetRemainingAmmo(ammoType);
            if ((currentAmmoCount + pCastEventData->GetStatValue()) > 99)
            {
                pAmmoComponent->SetAmmo(ammoType, 99);
            }
            else
            {
                pAmmoComponent->AddAmmo(ammoType, pCastEventData->GetStatValue());
            }
        }
        else
        {
            pAmmoComponent->SetAmmo(ammoType, pCastEventData->GetStatValue());
        }
    }
    else
    {
        assert(false && "Unknown player stat !");
    }
}

void ClawGameLogic::CheckpointReachedDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Checkpoint_Reached> pCastEventData = static_pointer_cast<EventData_Checkpoint_Reached>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    m_CurrentSpawnPosition = pCastEventData->GetSpawnPoint();

    if (pCastEventData->IsSaveCheckpoint())
    {
        CheckpointSave checkpointSave;
        
        auto pScoreComponent = MakeStrongPtr(pActor->GetComponent<ScoreComponent>(ScoreComponent::g_Name));
        auto pHealthComponent = MakeStrongPtr(pActor->GetComponent<HealthComponent>(HealthComponent::g_Name));
        auto pLifeComponent = MakeStrongPtr(pActor->GetComponent<LifeComponent>(LifeComponent::g_Name));
        auto pAmmoComponent = MakeStrongPtr(pActor->GetComponent<AmmoComponent>(AmmoComponent::g_Name));
        assert(pScoreComponent);
        assert(pHealthComponent);
        assert(pLifeComponent);
        assert(pAmmoComponent);

        checkpointSave.checkpointIdx = pCastEventData->GetSaveCheckpointNumber();
        checkpointSave.score = pScoreComponent->GetScore();
        checkpointSave.health = pHealthComponent->GetHealth();
        checkpointSave.lives = pLifeComponent->GetLives();
        checkpointSave.bulletCount = pAmmoComponent->GetRemainingAmmo(AmmoType_Pistol);
        checkpointSave.magicCount = pAmmoComponent->GetRemainingAmmo(AmmoType_Magic);
        checkpointSave.dynamiteCount = pAmmoComponent->GetRemainingAmmo(AmmoType_Dynamite);

        m_pGameSaveMgr->AddCheckpointSave(m_pCurrentLevel->GetLevelNumber(), checkpointSave);

        // If not in testing mode
        if (m_pGameSaveMgr->IsSaveSupported() && !g_pApp->GetGlobalOptions()->loadAllLevelSaves)
        {
            TiXmlDocument saveGamesDoc;
            saveGamesDoc.LinkEndChild(m_pGameSaveMgr->ToXml());
            std::string savesFilePath = g_pApp->GetGameConfig()->userDirectory + g_pApp->GetGameConfig()->savesFile;
            saveGamesDoc.SaveFile(savesFilePath.c_str());
        }
    }
}

void ClawGameLogic::ClawDiedDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Claw_Died> pCastEventData = static_pointer_cast<EventData_Claw_Died>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    IEventMgr* pEventMgr = IEventMgr::Get();
    pEventMgr->VTriggerEvent(IEventDataPtr(new EventData_Modify_Player_Stat(pCastEventData->GetActorId(), PlayerStat_Lives, -1, true)));

    // On the final death (no lives left) don't revive/respawn Claw — the game-over
    // screen takes over. Claw is held in his death pose by ClawControllableComponent
    // (it skips the physics/animation restore and pauses the death animation).
    if (pCastEventData->GetRemainingLives() < 0)
    {
        return;
    }

    pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Modify_Player_Stat(pCastEventData->GetActorId(), PlayerStat_Health, 1000, true)));

    // Clamp Claw to the floor when spawning him
    Point spawnPoint = m_CurrentSpawnPosition;
    Point toPoint = spawnPoint + Point(0, 300);
    RaycastResult raycastDown = m_pPhysics->VRayCast(spawnPoint, toPoint, (CollisionFlag_Solid | CollisionFlag_Ground | CollisionFlag_All));
    if (!raycastDown.foundIntersection)
    {
        LOG_WARNING("Failed to clamp Claw down from position: " + spawnPoint.ToString());
    }
    else
    {
        double deltaY = raycastDown.deltaY - m_pPhysics->VGetAABB(pActor->GetGUID(), true).h / 2;
        spawnPoint = spawnPoint + Point(0, deltaY - 9);
    }

    pEventMgr->VQueueEvent(IEventDataPtr(new EventData_Teleport_Actor(pCastEventData->GetActorId(), spawnPoint)));
}

void ClawGameLogic::UpdatedPowerupStatusDelegate(IEventDataPtr pEventData)
{
    shared_ptr<EventData_Updated_Powerup_Status> pCastEventData = static_pointer_cast<EventData_Updated_Powerup_Status>(pEventData);

    StrongActorPtr pActor = MakeStrongPtr(VGetActor(pCastEventData->GetActorId()));
    if (!pActor)
    {
        return;
    }

    // Clear all existing effects
    shared_ptr<PhysicsComponent> pPhysicsComponent = pActor->GetPhysicsComponent();
    shared_ptr<ActorRenderComponent> pARC =
        MakeStrongPtr(pActor->GetComponent<ActorRenderComponent>());
    shared_ptr<HealthComponent> pHealthComponent =
        MakeStrongPtr(pActor->GetComponent<HealthComponent>());
    
    if (pPhysicsComponent)
    {
        // Clear Catnip
        pPhysicsComponent->SetMaxJumpHeight((int)g_pApp->GetGlobalOptions()->maxJumpHeight);
    }
    if (pARC)
    {
        // Clear invisibility
        pARC->SetAlpha(255);
        m_pPhysics->VChangeCollisionFlag(
            pCastEventData->GetActorId(),
            CollisionFlag_InvisibleController,
            CollisionFlag_Controller);
    }
    if (pHealthComponent)
    {
        // Clear invulnerability
        pHealthComponent->SetInvulnerable(false);
        pARC->SetColorMod(COLOR_WHITE);
    }

    // Apply new effect if applicable
    if (pCastEventData->GetPowerupType() == PowerupType_Catnip)
    {
        assert(pPhysicsComponent);

        if (!pCastEventData->IsPowerupFinished())
        {
            pPhysicsComponent->SetMaxJumpHeight((int)g_pApp->GetGlobalOptions()->powerupMaxJumpHeight);
        }
    }
    else if (pCastEventData->GetPowerupType() == PowerupType_Invisibility)
    {
        assert(pARC);

        if (!pCastEventData->IsPowerupFinished())
        {
            pARC->SetAlpha(127);
            m_pPhysics->VChangeCollisionFlag(
                pCastEventData->GetActorId(),
                CollisionFlag_Controller,
                CollisionFlag_InvisibleController);
        }
    }
    else if (pCastEventData->GetPowerupType() == PowerupType_Invulnerability)
    {
        assert(pARC);
        assert(pHealthComponent);

        if (!pCastEventData->IsPowerupFinished())
        {
            pHealthComponent->SetInvulnerable(true);

            SDL_Color invulnerabilityColor;
            invulnerabilityColor.r = 255;
            invulnerabilityColor.g = 0;
            invulnerabilityColor.b = 0;
            invulnerabilityColor.a = 255;
            pARC->SetColorMod(invulnerabilityColor);
        }
    }
}