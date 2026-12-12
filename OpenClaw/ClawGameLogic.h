#ifndef __CLAWGAMELOGIC_H__
#define __CLAWGAMELOGIC_H__

#include "Engine/GameApp/BaseGameLogic.h"

class ClawGameLogic : public BaseGameLogic
{
public:
    ClawGameLogic();
    virtual ~ClawGameLogic();

    virtual void VMoveActor(const uint32_t actorId, Point newPosition);

    virtual void VChangeState(GameState newState);
    virtual void VAddView(shared_ptr<IGameView> pView, uint32 actorId = INVALID_ACTOR_ID);

    void BeginGrab(uint32 playerId);
    void EndGrab(bool launch);
    void VOnUpdate(uint32 msDiff) override;

    // Delegates
    void PlayerActorAssignmentDelegate(IEventDataPtr pEventData);
    void ControlledActorStartMoveDelegate(IEventDataPtr pEventData);
    void ControlledActorStartClimbDelegate(IEventDataPtr pEventData);
    void ActorFireDelegate(IEventDataPtr pEventData);
    void ActorFireEndedDelegate(IEventDataPtr pEventData);
    void ActorAttackDelegate(IEventDataPtr pEventData);
    void NewLifeDelegate(IEventDataPtr pEventData);
    void TeleportActorDelegate(IEventDataPtr pEventData);
    void RequestChangeAmmoTypeDelegate(IEventDataPtr pEventData);
    void ModifyActorStatDelegate(IEventDataPtr pEventData);
    void CheckpointReachedDelegate(IEventDataPtr pEventData);
    void ClawDiedDelegate(IEventDataPtr pEventData);
    void UpdatedPowerupStatusDelegate(IEventDataPtr pEventData);

protected:
    virtual bool VLoadGameDelegate(TiXmlElement* pLevelData);

private:
    void PositionHeldActor(const StrongActorPtr& player, const StrongActorPtr& held);
    enum class Release { Cancel, Drop, Toss };
    void ReleaseHeld(Release reason);
    void UpdateThrows(uint32 msDiff);
    uint32 m_Grabber = INVALID_ACTOR_ID;
    uint32 m_Held = INVALID_ACTOR_ID;
    uint32 m_ChargeMs = 0;
    uint32 m_ChargeTicks = 0;
#ifdef __EMSCRIPTEN__
    void ReportThrows();
    SDL_Rect m_GripBounds{};
#endif
    uint32 m_CarryMs = 0;
    uint32 m_LiftMs = 0;
    uint32 m_WindupMs = 0;
    bool m_ReleaseQueued = false;
    bool m_SettlingFromKeg = false;
    Point m_GrabOrigin;
    enum class ThrowPhase { Flying, FallingAfterHit, KnockedDown };
    struct Throw
    {
        uint32 actor;
        uint32 source;
        double releaseX;
        bool dropped;
        uint32 elapsed = 0;
        ThrowPhase phase = ThrowPhase::Flying;
    };
    std::vector<Throw> m_Throws;

    void RegisterAllDelegates();
    void RemoveAllDelegates();
};

#endif