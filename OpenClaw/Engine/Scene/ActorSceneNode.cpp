#include "Scene.h"
#include "../../ThrowTuning.h"
#include "ActorSceneNode.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Graphics2D/Image.h"
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../Actor/Actor.h"
#include "../Actor/Components/ControllableComponent.h"
#include "../Actor/Components/PowerupSparkleAIComponent.h"
#include "../Actor/Components/EnemyAI/EnemyAIComponent.h"
#include "../Actor/Components/AIComponents/ProjectileAIComponent.h"
#include "../Actor/Components/PickupComponents/PickupComponent.h"
#include "../Actor/Components/GlitterComponent.h"
#include <algorithm>
#include <cctype>

SDL2ActorSceneNode::SDL2ActorSceneNode(const uint32 actorId,
    BaseRenderComponent* pRenderComponent,
    RenderPass renderPass,
    Point position,
    int32 zCoord)
    : SceneNode(actorId, pRenderComponent, renderPass, position, zCoord)
{
    
}

SDL2ActorSceneNode::~SDL2ActorSceneNode()
{

}

void SDL2ActorSceneNode::VRender(Scene* pScene)
{
    // In Claw every actor is a rectangle which simplifies stuff A LOT. Keep this is mind
    // in case of engine transition to another project.
    ActorRenderComponent* arc = static_cast<ActorRenderComponent*>(m_pRenderComponent);
    
    shared_ptr<Image> actorImage = MakeStrongPtr(arc->GetCurrentImage());
    if (!actorImage)
    {
        LOG_WARNING("Trying to render actor without active image. ActorId: " + ToStr(m_Properties.GetActorId()));
        return;
    }

    if (!arc->IsVisible())
    {
        return;
    }

    shared_ptr<CameraNode> pCamera = pScene->GetCamera();
    if (!pCamera)
    {
        LOG_ERROR("Trying to render without active camera. ActorId: " + ToStr(m_Properties.GetActorId()));
        return;
    }

    //LOG("Rendering actorId: " + ToStr(m_Properties.GetActorId()));

    // Actor rect: Top-Left coordinates of actors rectangle and its width-height. It is up to
    // render component to provide us correct data. This just renders stuff without assuming anything.
    // Also image offset is taken into account when calculating position rect.
    // For more info go to VGetPositionRect()'s definition.
    // const SDL_Rect actorWorldRect = arc->VGetPositionRect();
    const SDL_Rect cameraRect = pCamera->GetCameraRect();
    int32 offsetX = arc->IsMirrored() ? -actorImage->GetOffsetX() : actorImage->GetOffsetX();
    int32 offsetY = arc->IsInverted() ? -actorImage->GetOffsetY() : actorImage->GetOffsetY();
    // Interpolate between the previous and current logic-tick position so motion is
    // smooth when the display refreshes faster than the fixed logic rate.
    const Point renderPos = m_Properties.GetInterpolatedPosition(g_pApp->GetInterpolationAlpha(), g_pApp->GetLogicTick());
    SDL_Rect renderRect =
    {
        (int)renderPos.x - actorImage->GetWidth() / 2  + offsetX - cameraRect.x,
        (int)renderPos.y - actorImage->GetHeight() / 2 + offsetY - cameraRect.y,
        actorImage->GetWidth(),
        actorImage->GetHeight()
    };

    const bool down = arc->GetFloorOffset() > 0;
    if (down)
    {
        if (ThrowTuning::HiddenDuringKnockdown(arc->GetKnockdownTime())) return;
        // The officer's thrown ANI has one still frame. Rock the shoulders
        // and kick the legs in short bursts while keeping the back grounded.
        static constexpr int kicks[] = {0, 3, 5, 2, 0, 0, 2, 4, 1, 0};
        const int kick = kicks[(arc->GetKnockdownTime() / 50) % 10];
        renderRect.h -= kick;
        renderRect.x += (arc->IsMirrored() ? -1 : 1) * (kick / 2);
        renderRect.y = int(renderPos.y) + arc->GetFloorOffset() - renderRect.h - cameraRect.y;
    }

    // Do not render anything which is not seen
    if (renderRect.x > cameraRect.w ||
        renderRect.y > cameraRect.h ||
        renderRect.x + renderRect.w < 0 ||
        renderRect.y + renderRect.h < 0) {
        return;
    }

    RenderBackend* renderer = pScene->GetRenderer();
    renderer->SetAlphaMod(actorImage->GetTexture(), arc->GetAlpha());

    SDL_Color colorMod = arc->GetColorMod();
    renderer->SetColorMod(actorImage->GetTexture(), colorMod.r, colorMod.g, colorMod.b);

    // Classify once: the WebGPU backend scales glow per class (characters less, magic more).
    if (m_DrawClass < 0)
    {
        m_DrawClass = 0;
        if (StrongActorPtr pActor = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(m_Properties.GetActorId())))
        {
            ProjectileAIComponent* pProjectile = pActor->GetRawComponent<ProjectileAIComponent>();
            if (pProjectile && pProjectile->GetDamageType() == DamageType_Magic) { m_DrawClass = 4; }
            else if (pActor->GetRawComponent<PowerupSparkleAIComponent>()) { m_DrawClass = 4; }
            else if (pActor->GetRawComponent<ControllableComponent>() || pActor->GetRawComponent<EnemyAIComponent>()) { m_DrawClass = 1; }
            else if (pActor->GetRawComponent<TreasurePickupComponent>() || pActor->GetRawComponent<PowerupPickupComponent>() ||
                     pActor->GetRawComponent<GlitterComponent>()) { m_DrawClass = 3; }  // narrow glow
            else
            {
                // Fire and light sources are plain decor actors: only their image set name tells them apart.
                std::string name = pActor->GetName();
                std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::toupper(c); });
                // Flames and explosions get the boosted glow. Sparkles and other lights get the normal one: the
                // glitter drawn over coins and treasure is such a sprite, so boosting it makes gold blaze.
                static const char* const kFireNames[] = {
                    "TORCH", "CANDLE", "LANTERN", "LAMP", "FIREPIT", "FIREARCH", "FIREBALL", "FIRE1", "FLAME", "LAVA",
                    "EXPLOS", "BRAZIER"
                };
                static const char* const kLightNames[] = {
                    "LIGHTFX", "WINDOWLIGHT", "CRYSTALIGHT", "GLOW", "SPARKLE", "GLITTER"
                };
                const auto matches = [&name](const char* key) { return name.find(key) != std::string::npos; };
                if (!matches("SWORD"))
                {
                    if (std::any_of(std::begin(kFireNames), std::end(kFireNames), matches)) { m_DrawClass = 2; }
                    else if (std::any_of(std::begin(kLightNames), std::end(kLightNames), matches)) { m_DrawClass = 3; }
                }
            }
        }
    }
    renderer->SetDrawClass(m_DrawClass);
    const auto flip = arc->IsMirrored() ? RBFlip::Horizontal : RBFlip::None;
    const int lean = arc->GetUpperBodyLean();
    if (lean == 0)
    {
        renderer->Copy(actorImage->GetTexture(), nullptr, RBRectFrom(renderRect), flip);
    }
    else
    {
        // Draw contiguous pixel bands. Keep the hands together at the top
        // and taper the offset to zero at the belt, leaving the legs fixed.
        const int pivot = renderRect.h * 3 / 5;
        const int hands = renderRect.h / 8;
        int y = 0;
        for (int shift = lean; shift >= 0; --shift)
        {
            const int end = shift ? hands + (pivot - hands) * (lean - shift) / lean : renderRect.h;
            const int dx = arc->IsMirrored() ? shift : -shift;
            const RBRect src{0, y, renderRect.w, end - y};
            const RBRect dst{renderRect.x + dx, renderRect.y + y, src.w, src.h};
            renderer->Copy(actorImage->GetTexture(), &src, dst, flip);
            y = end;
        }
    }
    renderer->SetDrawClass(0);
}
