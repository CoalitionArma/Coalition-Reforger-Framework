//------------------------------------------------------------------------------------------------
//! What a player sees between dying and spectator: their own body falls, seen from its eyes (or from
//! behind, if they were in third person), their vision closes in and goes black, and spectator fades in.
//!
//! The Lobby keeps the player on the body for COA_Gamemode.GetDeathSequenceMs (the CRF Death Sequence
//! attribute); vanilla already has the camera for a dead character. This class is the client's part, the
//! black over everything. It starts when the local character dies and ends when the client has been set up
//! as a spectator or in a new body (COA_PlayerControllerManager).
//!
//! The layout sits above the menus, so spectator can open behind it, and below the killed-by card.
class CRF_DeathSequence
{
	protected static const ResourceName LAYOUT = "{6258EC3684C7E584}UI/layouts/HUD/ScreenEffects/CRF_DeathFade.layout";
	protected static const int CLEAR_MS = 1000;			// the fall is seen clearly before the fade starts
	protected static const int BLACK_MS = 500;			// fully black before the server moves the player
	protected static const float REVEAL_SECONDS = 1.2;	// spectator (or the new body) fading in
	protected static const int STUCK_MS = 6000;			// give the screen back if spectator never comes

	protected static Widget s_wRoot;
	protected static bool s_bRunning;
	protected static int s_iBlackTick;

	//------------------------------------------------------------------------------------------------
	static bool IsEnabled()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		return gamemode && gamemode.m_GamemodeState == COA_EGamemodeState.GAME && gamemode.GetDeathSequenceMs() > 0;
	}

	//------------------------------------------------------------------------------------------------
	//! How long the picture stays clear, in seconds. Shorter sequences keep the proportions.
	static float GetClearSeconds()
	{
		return Math.Min(CLEAR_MS, GetLengthMs() * 0.25) / 1000;
	}

	//------------------------------------------------------------------------------------------------
	//! How long the fade to black takes after that, in seconds
	static float GetFadeSeconds()
	{
		float length = GetLengthMs();
		float black = Math.Min(BLACK_MS, length * 0.15);
		return Math.Max((length - black) / 1000 - GetClearSeconds(), 0.1);
	}

	//------------------------------------------------------------------------------------------------
	protected static int GetLengthMs()
	{
		COA_Gamemode gamemode = COA_Gamemode.GetInstance();
		if (!gamemode)
			return 0;

		return gamemode.GetDeathSequenceMs();
	}

	//------------------------------------------------------------------------------------------------
	//! Client: the local player's character just died
	static void Start()
	{
		if (s_bRunning || !IsEnabled())
			return;

		// Not looking through their character (Game Master, a scripted camera): nothing to fade
		PlayerController playerController = GetGame().GetPlayerController();
		CameraManager cameraManager = GetGame().GetCameraManager();
		if (!playerController || !cameraManager || cameraManager.CurrentCamera() != playerController.GetPlayerCamera())
			return;

		if (!s_wRoot)
			s_wRoot = GetGame().GetWorkspace().CreateWidgets(LAYOUT);

		if (!s_wRoot)
			return;

		s_bRunning = true;

		// An open map or inventory would hide the fall
		GetGame().GetMenuManager().CloseAllMenus();

		float clearSeconds = GetClearSeconds();
		float fadeSeconds = GetFadeSeconds();
		int blackInMs = (clearSeconds + fadeSeconds) * 1000;	// whole number first: the tick count is too big for a float
		s_iBlackTick = System.GetTickCount() + blackInMs;

		// UI blends in linear light, where an even fade looks clear for most of the time and then drops.
		// Easing out makes it look even.
		AnimateWidget.StopAllAnimations(s_wRoot);
		s_wRoot.SetOpacity(0);
		s_wRoot.SetVisible(true);
		WidgetAnimationOpacity fade = AnimateWidget.Opacity(s_wRoot, 1, 1 / fadeSeconds);
		if (fade)
		{
			fade.SetCurve(EAnimationCurve.EASE_OUT_QUAD);
			fade.SetDelay(clearSeconds);
		}

		GetGame().GetCallqueue().Remove(End);
		GetGame().GetCallqueue().CallLater(End, GetLengthMs() + STUCK_MS, false);

		COA_KilledByCard.CRF_HoldUntilBlack();
	}

	//------------------------------------------------------------------------------------------------
	//! Client: the body is gone, so there is nothing left to look at until spectator
	static void CutToBlack()
	{
		if (!s_bRunning || !s_wRoot)
			return;

		AnimateWidget.StopAllAnimations(s_wRoot);
		s_wRoot.SetOpacity(1);
	}

	//------------------------------------------------------------------------------------------------
	//! Client: the player is in spectator or in a new body - fade that in
	static void End()
	{
		if (!s_bRunning)
			return;

		s_bRunning = false;
		GetGame().GetCallqueue().Remove(End);

		if (!s_wRoot)
			return;

		AnimateWidget.StopAllAnimations(s_wRoot);
		WidgetAnimationOpacity reveal = AnimateWidget.Opacity(s_wRoot, 0, 1 / REVEAL_SECONDS, true);
		if (reveal)
			reveal.SetCurve(EAnimationCurve.EASE_IN_QUAD);
	}

	//------------------------------------------------------------------------------------------------
	//! Client: the mission is being left. Statics and root widgets outlive it, so nothing may stay behind
	static void Clear()
	{
		s_bRunning = false;
		if (!s_wRoot)
			return;

		AnimateWidget.StopAllAnimations(s_wRoot);
		s_wRoot.RemoveFromHierarchy();
		s_wRoot = null;
	}

	//------------------------------------------------------------------------------------------------
	//! Client: ms until the screen is black, 0 when no sequence is playing
	static int GetMsUntilBlack()
	{
		if (!s_bRunning)
			return 0;

		return Math.Max(s_iBlackTick - System.GetTickCount(), 0);
	}
}

//------------------------------------------------------------------------------------------------
modded class SCR_CharacterControllerComponent
{
	//------------------------------------------------------------------------------------------------
	override void OnLifeStateChanged(ECharacterLifeState previousLifeState, ECharacterLifeState newLifeState, bool isJIP)
	{
		super.OnLifeStateChanged(previousLifeState, newLifeState, isJIP);

		if (isJIP || newLifeState != ECharacterLifeState.DEAD || RplSession.Mode() == RplMode.Dedicated)
			return;

		if (GetOwner() == SCR_PlayerController.GetLocalControlledEntity())
			CRF_DeathSequence.Start();
	}
}

//------------------------------------------------------------------------------------------------
//! The client is set up as a spectator or in a new body: camera and menu are in place
modded class COA_PlayerControllerManager
{
	//------------------------------------------------------------------------------------------------
	override void InitilizeLocalSpectator(IEntity playerCharacter)
	{
		super.InitilizeLocalSpectator(playerCharacter);
		CRF_DeathSequence.End();
	}

	//------------------------------------------------------------------------------------------------
	override void InitilizeLocalCharacter()
	{
		super.InitilizeLocalCharacter();
		CRF_DeathSequence.End();
	}
}

//------------------------------------------------------------------------------------------------
//! Vanilla's death overlay is black within a fraction of a second (its "durations" are animation speeds).
//! During the sequence the same overlay closes in along with the fade.
modded class SCR_DeathScreenEffect
{
	//------------------------------------------------------------------------------------------------
	override protected void DeathEffect()
	{
		if (!CRF_DeathSequence.IsEnabled())
		{
			super.DeathEffect();
			return;
		}

		CRF_CloseIn();
	}

	//------------------------------------------------------------------------------------------------
	override protected void InstaDeathEffect()
	{
		if (!CRF_DeathSequence.IsEnabled())
		{
			super.InstaDeathEffect();
			return;
		}

		// Also raised by every change of the head's state, on a living character too
		if (m_pDamageManager && m_pDamageManager.GetState() == EDamageState.DESTROYED)
			CRF_CloseIn();
	}

	//------------------------------------------------------------------------------------------------
	protected void CRF_CloseIn()
	{
		// Once per death: a later hit to the body's head raises InstaDeathEffect again
		if (!m_wDeath || m_wDeath.GetMaskProgress() > 0 || AnimateWidget.IsAnimatingType(m_wDeath, WidgetAnimationAlphaMask))
			return;

		float clearSeconds = CRF_DeathSequence.GetClearSeconds();
		float speed = 1 / CRF_DeathSequence.GetFadeSeconds();

		AnimateWidget.StopAllAnimations(m_wDeath);
		m_wDeath.SetOpacity(0);

		WidgetAnimationOpacity opacity = AnimateWidget.Opacity(m_wDeath, 1, speed, true);
		if (opacity)
			opacity.SetDelay(clearSeconds);

		WidgetAnimationAlphaMask mask = AnimateWidget.AlphaMask(m_wDeath, 1, speed);
		if (mask)
			mask.SetDelay(clearSeconds);
	}
}

//------------------------------------------------------------------------------------------------
//! A player who dies while knocked out keeps the narrowed vision. Vanilla counts "not unconscious any
//! more" as waking up and would clear it just before the fade to black.
modded class SCR_UnconsciousScreenEffect
{
	//------------------------------------------------------------------------------------------------
	override protected void UnconsciousnessEffect(bool conscious)
	{
		if (conscious && m_CharacterController && m_CharacterController.IsDead() && CRF_DeathSequence.IsEnabled())
			return;

		super.UnconsciousnessEffect(conscious);
	}
}
