//------------------------------------------------------------------------------------
// CRF_GrenadeTrajectoryPreview: while the player holds the throw input with a grenade in hand, draw
// the path the grenade will fly and mark where it first lands.
//
// Local player only, nothing is sent over the network. Started and stopped by the modded
// SCR_CharacterControllerComponent at the end of this file when the player takes or loses control
// of a character.
//
// Flight model. The engine's own prediction (ProjectileMoveComponent.GetProjectileSimulationResult)
// only works with projectile debugging on, so the path is simulated here:
//   - launch speed: InitSpeed of the grenade's GrenadeMoveComponent (30 m/s on the M67),
//   - gravity 9.81 m/s2,
//   - air drag that grows with the square of the speed (DRAG below).
// DRAG was measured from a real M67 in flight (velocities logged 0.1 to 1.2 s after launch, all
// within 0.05 m/s of this model) and gives the 36-38 m maximum range of vanilla's AI grenade table
// (Configs/Weapons/AIBallisticTables/AIBT_Grenade_M67.conf). Other grenades are assumed to fly alike.
// The launch direction is where the camera looks; the launch point is an estimate of where
// the hand lets go (LAUNCH_* below), since the real point comes from the throw animation.
// The path ends at the first surface it meets: bounces and rolling are not predicted.
//
// Cost. The path follows the camera every frame so it moves smoothly: the entity that carries the
// mesh (CRF_GrenadeTrajectoryEntity, below) calls Update from its EOnFrame. A frame with no throw
// held is two checks, and a frame whose aim has not moved redraws nothing. A frame that does
// redraw flies the grenade again (up to MAX_POINTS traces) and builds a new mesh.
//
// Lob. With a grenade in hand the scroll wheel picks between the normal throw (wheel down, action
// CRF_GrenadeModeThrow) and a lob (wheel up, CRF_GrenadeModeLob): a slow, steep toss for getting a
// grenade over a wall the thrower stands next to. Scrolling shows the path for SCROLL_SHOW_TIME ms
// so the mode can be seen before the pin is pulled.
// The engine throws the grenade itself and gives script no say in its direction or speed, so a
// lob is made after the fact. This class watches the grenade it saw in the hand when the throw
// was let go; once it has left the hand and is moving, the server launches it again on the lob
// path (ServerLob below; a client asks through COA_PlayerRplToAuthorityManager.LobGrenade) and
// tells the clients to do the same (COA_RplBroadcastManager.RelaunchGrenade).
// GetLobVelocity is the one definition of that path, used by the server and by this preview.
// Each lob writes "CRF grenade lob:" lines to the log with the speeds before and after.
//
// Drawing. Debug shapes do not render in the retail client, so the path is a generated mesh on one
// local entity, the way vanilla draws Game Master area borders (SCR_Shape.CreateAreaMesh): round
// dots evenly spaced along the path and turned towards the camera, growing with distance so they
// look the same size all the way, with a larger one where it lands.
//------------------------------------------------------------------------------------
class CRF_GrenadeTrajectoryPreview
{
	//! Simulation step (s) and the longest flight shown (s)
	protected static const float STEP = 0.05;
	protected static const float MAX_FLIGHT_TIME = 4.5;

	//! Points of the path: MAX_FLIGHT_TIME / STEP + 1
	protected static const int MAX_POINTS = 91;

	protected static const float GRAVITY = 9.81;

	//! Air drag: the grenade slows by DRAG * speed * speed each second (1/m)
	protected static const float DRAG = 0.0247;

	//! Used when the grenade prefab does not say
	protected static const float DEFAULT_INIT_SPEED = 30;
	protected static const float DEFAULT_LINEAR_DAMPING = 0.4;

	//! Where the hand lets go, from the eyes: forward along the aim, to the right, up (m).
	//! An overhand throw lets go beside and above the head. Measured from logged throws.
	protected static const float LAUNCH_FORWARD = 0;
	protected static const float LAUNCH_RIGHT = 0.1;
	protected static const float LAUNCH_UP = 0.25;

	//! The engine throws slightly left of and below where the camera looks (tangent of 0.56 and
	//! 0.7 degrees), measured from logged throws
	protected static const float AIM_LEFT = 0.0098;
	protected static const float AIM_DOWN = 0.0122;

	//! The aim has to move this much before the path is worked out again
	protected static const float MOVE_THRESHOLD_SQ = 0.0001;

	//! Colour and transparency of the path live in this material
	protected static const ResourceName MATERIAL = "{7C1E5A93D2B8460F}Assets/Editor/GrenadeTrajectory/CRF_GrenadeTrajectory.emat";

	//! The landing dot on a surface the grenade will bounce off, such as a wall or a closed window
	protected static const ResourceName MATERIAL_BOUNCE = "{3E9A61D4B7C2058F}Assets/Editor/GrenadeTrajectory/CRF_GrenadeTrajectoryBounce.emat";

	//! A surface steeper than this bounces the grenade away: the upward part of its normal is
	//! below this value (0.7 is a 45 degree slope)
	protected static const float BOUNCE_NORMAL_UP = 0.7;

	//! Distance between dots along the path (m). A path too long for MAX_DOTS spreads them further apart.
	protected static const float DOT_SPACING = 3;

	//! Dots on the path, not counting the landing one. The mesh arrays below are sized from it.
	protected static const int MAX_DOTS = 14;

	//! The landing dot is only drawn when the grenade lands within this distance of the thrower (m)
	protected static const float IMPACT_SHOW_DISTANCE = 10;

	//! Corners of a dot; with DOT_CORNERS - 2 triangles each
	protected static const int DOT_CORNERS = 8;

	//! Radius of a dot (m): DOT_SIZE_BASE + DOT_SIZE_PER_METRE * distance from the camera
	protected static const float DOT_SIZE_BASE = 0.01;
	protected static const float DOT_SIZE_PER_METRE = 0.004;

	//! Radius of the landing dot (m), same rule
	protected static const float IMPACT_SIZE_BASE = 0.03;
	protected static const float IMPACT_SIZE_PER_METRE = 0.012;

	//! Lob: launch speed (m/s), and its angle above the horizon: the aim's own angle plus
	//! LOB_PITCH_ADDED, kept between LOB_PITCH_MIN and LOB_PITCH_MAX (degrees)
	protected static const float LOB_SPEED = 13;
	protected static const float LOB_PITCH_ADDED = 30;
	protected static const float LOB_PITCH_MIN = 30;
	protected static const float LOB_PITCH_MAX = 80;

	//! How long the path stays visible after the scroll wheel picked a mode (ms)
	protected static const float SCROLL_SHOW_TIME = 2000;

	//! How long after the throw is let go the grenade is watched for leaving the hand (ms)
	protected static const float WATCH_TIME = 3000;

	protected static const string ACTION_LOB = "CRF_GrenadeModeLob";
	protected static const string ACTION_THROW = "CRF_GrenadeModeThrow";

	protected static ref CRF_GrenadeTrajectoryPreview s_Instance;

	// The next grenade is lobbed instead of thrown
	protected bool m_bLob;
	protected bool m_bWasThrowing;

	// The grenade that was in the hand while the throw was held, and until when to watch it
	protected IEntity m_WatchedGrenade;
	protected float m_fWatchUntil;
	protected float m_fShowUntil;

	protected ChimeraCharacter m_Character;

	// The grenade the cached numbers below belong to
	protected ResourceName m_sGrenadePrefab;
	protected float m_fInitSpeed;

	protected vector m_aPoints[91];

	// Mesh: MAX_DOTS dots of DOT_CORNERS vertices and DOT_CORNERS - 2 triangles
	protected vector m_aVerts[112];
	protected float m_aUVs[224];
	protected int m_aIndices[252];
	protected int m_iVertexCount;
	protected int m_iIndexCount;

	// Where the corners of a dot sit around its centre
	protected float m_aCornerX[8];
	protected float m_aCornerY[8];
	protected IEntity m_Entity;
	protected ref Resource m_MeshResource;

	// The landing dot is a mesh of its own, so it can have its own colour
	protected IEntity m_ImpactEntity;
	protected ref Resource m_ImpactResource;
	protected bool m_bShown;
	protected ref TraceParam m_Trace = new TraceParam();
	protected ref array<IEntity> m_aTraceExcluded = {};

	protected vector m_vLastStart;
	protected vector m_vLastVelocity;

	//------------------------------------------------------------------------------------------------
	void CRF_GrenadeTrajectoryPreview()
	{
		for (int i = 0; i < DOT_CORNERS; i++)
		{
			float angle = Math.PI2 * i / DOT_CORNERS;
			m_aCornerX[i] = Math.Cos(angle);
			m_aCornerY[i] = Math.Sin(angle);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Velocity a lobbed grenade leaves the hand with, for a thrower aiming along aimDirection.
	//! The thrower's own velocity is not included.
	static vector GetLobVelocity(vector aimDirection)
	{
		float pitch = Math.Asin(Math.Clamp(aimDirection[1], -1, 1)) * Math.RAD2DEG;
		pitch = Math.Clamp(pitch + LOB_PITCH_ADDED, LOB_PITCH_MIN, LOB_PITCH_MAX) * Math.DEG2RAD;

		vector heading = Vector(aimDirection[0], 0, aimDirection[2]);
		if (heading.LengthSq() < 0.0001)
			heading = vector.Forward;

		heading.Normalize();
		return (heading * Math.Cos(pitch) + vector.Up * Math.Sin(pitch)) * LOB_SPEED;
	}

	//------------------------------------------------------------------------------------------------
	//! Launch speed and speed decay of a grenade, read from its prefab
	static void ReadFlightModel(notnull IEntity grenade, out float initSpeed, out float damping)
	{
		initSpeed = DEFAULT_INIT_SPEED;
		damping = DEFAULT_LINEAR_DAMPING;

		EntityPrefabData prefabData = grenade.GetPrefabData();
		if (!prefabData)
			return;

		IEntitySource source = IEntitySource.Cast(prefabData.GetPrefab());
		if (!source)
			return;

		IEntityComponentSource moveSource = SCR_BaseContainerTools.FindComponentSource(source, "GrenadeMoveComponent");
		if (moveSource)
			moveSource.Get("InitSpeed", initSpeed);

		IEntityComponentSource bodySource = SCR_BaseContainerTools.FindComponentSource(source, "RigidBody");
		if (bodySource)
			bodySource.Get("LinearDamping", damping);

		if (initSpeed <= 0)
			initSpeed = DEFAULT_INIT_SPEED;

		damping = Math.Clamp(damping, 0, 0.99);
	}

	//------------------------------------------------------------------------------------------------
	//! Launch a grenade that is already in flight again, from where it is, with this velocity.
	//! The engine launches at the grenade's own InitSpeed along the direction given and adds the
	//! "parent velocity", so the difference between the two is passed as that.
	static void Relaunch(notnull IEntity grenade, vector velocity, IEntity thrower)
	{
		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(grenade.FindComponent(ProjectileMoveComponent));
		if (!move)
			return;

		float initSpeed, damping;
		ReadFlightModel(grenade, initSpeed, damping);

		vector direction = velocity.Normalized();
		// The thrower is passed as the parent as well, so the grenade does not collide with the
		// character it is still next to
		move.Launch(direction, velocity - direction * initSpeed, 1, grenade, thrower, thrower, null, null);
	}

	//------------------------------------------------------------------------------------------------
	protected static void LogFlight(IEntity grenade, IEntity thrower)
	{
		if (!grenade || !thrower)
			return;

		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(grenade.FindComponent(ProjectileMoveComponent));
		if (move)
			Print(string.Format("CRF grenade lob: in flight, offset from thrower %1, velocity %2", grenade.GetOrigin() - thrower.GetOrigin(), move.GetVelocity()));
	}

	//------------------------------------------------------------------------------------------------
	//! Server: turn the throw the engine has just made into a lob and tell the clients.
	//! \return false when the grenade is not flying yet (the caller may try again shortly)
	static bool ServerLob(notnull IEntity grenade, IEntity thrower)
	{
		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(grenade.FindComponent(ProjectileMoveComponent));
		if (!move)
			return false;

		vector throwerVelocity;
		if (thrower && thrower.GetPhysics())
			throwerVelocity = thrower.GetPhysics().GetVelocity();

		// The engine's throw: the aiming direction at launch speed, plus the thrower's movement
		vector before = move.GetVelocity();
		vector aim = before - throwerVelocity;
		if (aim.LengthSq() < 1)
			return false;

		aim.Normalize();
		vector velocity = GetLobVelocity(aim) + throwerVelocity;
		Relaunch(grenade, velocity, thrower);

		Print(string.Format("CRF grenade lob: server relaunch, velocity before %1, wanted %2, after %3", before, velocity, move.GetVelocity()));

		// Where the grenade is shortly after, to see whether it flies or stops
		GetGame().GetCallqueue().CallLater(LogFlight, 100, false, grenade, thrower);
		GetGame().GetCallqueue().CallLater(LogFlight, 300, false, grenade, thrower);
		GetGame().GetCallqueue().CallLater(LogFlight, 600, false, grenade, thrower);
		GetGame().GetCallqueue().CallLater(LogFlight, 1200, false, grenade, thrower);

		RplComponent rpl = RplComponent.Cast(grenade.FindComponent(RplComponent));
		COA_RplBroadcastManager broadcast = COA_RplBroadcastManager.GetInstance();
		if (rpl && broadcast)
			broadcast.RelaunchGrenade(rpl.Id(), grenade.GetOrigin(), velocity);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! The grenade in the character's hands, or null when the current weapon is not one
	static IEntity GetHeldGrenade(notnull ChimeraCharacter character)
	{
		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller)
			return null;

		BaseWeaponManagerComponent weaponManager = controller.GetWeaponManagerComponent();
		if (!weaponManager)
			return null;

		// GetCurrent() can hand back the character's weapon slot, whose owner is the character;
		// GetCurrentWeapon() is the weapon in that slot, as vanilla's own grenade checks use
		BaseWeaponComponent weapon = weaponManager.GetCurrentWeapon();
		if (!weapon)
			return null;

		IEntity weaponEntity = weapon.GetOwner();
		if (!weaponEntity || !weaponEntity.FindComponent(GrenadeMoveComponent))
			return null;

		return weaponEntity;
	}

	//------------------------------------------------------------------------------------------------
	//! Called when a character is taken over or given up by a player on this machine
	static void OnControlChanged(IEntity character, bool controlled)
	{
		// A dedicated server has nobody to draw for
		if (System.IsConsoleApp())
			return;

		if (controlled)
		{
			if (character != SCR_PlayerController.GetLocalControlledEntity())
				return;

			if (!s_Instance)
				s_Instance = new CRF_GrenadeTrajectoryPreview();

			s_Instance.Start(ChimeraCharacter.Cast(character));
			return;
		}

		if (s_Instance && s_Instance.m_Character == character)
			s_Instance.Stop();
	}

	//------------------------------------------------------------------------------------------------
	protected void Start(ChimeraCharacter character)
	{
		Stop();
		if (!character)
			return;

		m_Character = character;
		m_aTraceExcluded.Clear();
		m_aTraceExcluded.Insert(character);
		m_Trace.ExcludeArray = m_aTraceExcluded;
		m_Trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		m_Trace.LayerMask = EPhysicsLayerPresets.Projectile;

		// The entity both carries the mesh and drives Update once a frame
		m_Entity = GetGame().SpawnEntity(CRF_GrenadeTrajectoryEntity, character.GetWorld());
		m_ImpactEntity = GetGame().SpawnEntity(GenericEntity, character.GetWorld());

		m_bWasThrowing = false;
		m_fShowUntil = 0;
		m_WatchedGrenade = null;

		InputManager inputManager = GetGame().GetInputManager();
		if (inputManager)
		{
			inputManager.AddActionListener(ACTION_LOB, EActionTrigger.DOWN, OnModeLob);
			inputManager.AddActionListener(ACTION_THROW, EActionTrigger.DOWN, OnModeThrow);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnModeLob(float value, EActionTrigger trigger)
	{
		SetLob(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnModeThrow(float value, EActionTrigger trigger)
	{
		SetLob(false);
	}

	//------------------------------------------------------------------------------------------------
	//! Pick lob or throw; only with a grenade in hand
	protected void SetLob(bool lob)
	{
		if (!m_Character || !GetHeldGrenade(m_Character))
			return;

		// Show the path even when the mode was already this one, as an answer to the scroll
		m_fShowUntil = m_Character.GetWorld().GetWorldTime() + SCROLL_SHOW_TIME;

		if (lob == m_bLob)
			return;

		m_bLob = lob;
	}

	//------------------------------------------------------------------------------------------------
	//! After the throw was let go: wait for the grenade to leave the hand, log how the real throw
	//! compares with the preview and, in lob mode, have it lobbed
	protected void WatchThrown()
	{
		if (m_Character.GetWorld().GetWorldTime() > m_fWatchUntil)
		{
			m_WatchedGrenade = null;
			return;
		}

		// Still in the hand: the throw animation has not let go yet
		if (GetHeldGrenade(m_Character) == m_WatchedGrenade)
			return;

		ProjectileMoveComponent move = ProjectileMoveComponent.Cast(m_WatchedGrenade.FindComponent(ProjectileMoveComponent));
		if (!move || move.GetVelocity().LengthSq() < 1)
			return;

		IEntity grenade = m_WatchedGrenade;
		m_WatchedGrenade = null;

		// For checking the preview against the engine: what was drawn last, and what really happened
		Print(string.Format("CRF grenade throw: preview start %1 velocity %2 | real position %3 velocity %4 | eyes %5 lob %6", m_vLastStart, m_vLastVelocity, grenade.GetOrigin(), move.GetVelocity(), m_Character.EyePosition(), m_bLob));

		if (!m_bLob)
			return;

		Print(string.Format("CRF grenade lob: thrown with velocity %1, server here: %2", move.GetVelocity(), Replication.IsServer()));

		if (Replication.IsServer())
		{
			ServerLob(grenade, m_Character);
			return;
		}

		RplComponent rpl = RplComponent.Cast(grenade.FindComponent(RplComponent));
		COA_PlayerRplToAuthorityManager rplManager = COA_PlayerRplToAuthorityManager.GetInstance();
		if (rpl && rplManager)
			rplManager.LobGrenade(rpl.Id());
	}

	//------------------------------------------------------------------------------------------------
	//! Called by the mesh entity every frame
	static void OnFrame(IEntity entity)
	{
		if (s_Instance && s_Instance.m_Entity == entity)
			s_Instance.Update();
	}

	//------------------------------------------------------------------------------------------------
	protected static void DeleteEntity(IEntity entity)
	{
		if (entity)
			SCR_EntityHelper.DeleteEntityAndChildren(entity);
	}

	//------------------------------------------------------------------------------------------------
	protected void Stop()
	{
		m_Character = null;
		Hide();

		if (GetGame() && GetGame().GetInputManager())
		{
			GetGame().GetInputManager().RemoveActionListener(ACTION_LOB, EActionTrigger.DOWN, OnModeLob);
			GetGame().GetInputManager().RemoveActionListener(ACTION_THROW, EActionTrigger.DOWN, OnModeThrow);
		}

		// Stop can be reached from the entity's own EOnFrame, so it is deleted after this frame
		if (m_Entity && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().CallLater(DeleteEntity, 0, false, m_Entity);

		m_Entity = null;

		if (m_ImpactEntity && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().CallLater(DeleteEntity, 0, false, m_ImpactEntity);

		m_ImpactEntity = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void Hide()
	{
		if (m_Entity)
			m_Entity.SetObject(null, "");

		m_MeshResource = null;
		HideImpact();
		m_bShown = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void HideImpact()
	{
		if (m_ImpactEntity && m_ImpactResource)
			m_ImpactEntity.SetObject(null, "");

		m_ImpactResource = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void Update()
	{
		if (!m_Character)
		{
			Stop();
			return;
		}

		CharacterControllerComponent controller = m_Character.GetCharacterController();
		if (!controller)
			return;

		CharacterInputContext input = controller.GetInputContext();
		bool throwing = input && input.GetThrow() && !input.IsThrowCanceled() && !controller.IsDead();
		m_bWasThrowing = throwing;

		// The throw was just let go, so the grenade in the hand is about to fly
		if (!throwing && m_WatchedGrenade && m_fWatchUntil <= 0)
			m_fWatchUntil = m_Character.GetWorld().GetWorldTime() + WATCH_TIME;

		if (!throwing && m_WatchedGrenade)
			WatchThrown();

		// Not holding a throw and no recent scroll: the usual case, and the cheap way out
		if (!throwing)
		{
			if (m_fShowUntil > 0 && m_Character.GetWorld().GetWorldTime() > m_fShowUntil)
				m_fShowUntil = 0;

			if (m_fShowUntil <= 0)
			{
				if (m_bShown)
					Hide();

				return;
			}
		}

		IEntity grenade = GetHeldGrenade(m_Character);
		CameraManager cameraManager = GetGame().GetCameraManager();
		CameraBase camera;
		if (cameraManager)
			camera = cameraManager.CurrentCamera();

		if (!grenade || !camera)
		{
			if (m_bShown)
				Hide();

			return;
		}

		ReadGrenade(grenade);

		// Remember the grenade while the throw is held; it is watched once the throw is let go
		if (throwing)
		{
			m_WatchedGrenade = grenade;
			m_fWatchUntil = 0;
		}

		// The throw goes where the camera looks; the character's own aiming direction trails behind it
		vector cameraTransform[4];
		camera.GetWorldTransform(cameraTransform);
		vector direction = cameraTransform[2];
		// Cross product of the aim and up points to the character's left
		vector left = direction * vector.Up;
		left.Normalize();
		vector start = m_Character.EyePosition() + direction * LAUNCH_FORWARD - left * LAUNCH_RIGHT + vector.Up * LAUNCH_UP;

		// The engine's own small offset from the camera direction
		vector above = left * direction;
		direction = direction + left * AIM_LEFT - above * AIM_DOWN;
		direction.Normalize();

		// A grenade thrown on the move carries the thrower's speed
		vector velocity;
		if (m_bLob)
			velocity = GetLobVelocity(direction);
		else
			velocity = direction * m_fInitSpeed;

		Physics physics = m_Character.GetPhysics();
		if (physics)
			velocity = velocity + physics.GetVelocity();

		if (m_bShown && vector.DistanceSq(start, m_vLastStart) < MOVE_THRESHOLD_SQ && vector.DistanceSq(velocity, m_vLastVelocity) < MOVE_THRESHOLD_SQ)
			return;

		m_vLastStart = start;
		m_vLastVelocity = velocity;
		Draw(start, velocity, cameraTransform[3]);
	}

	//------------------------------------------------------------------------------------------------
	//! Launch speed and damping of this grenade, read from its prefab once per grenade type
	protected void ReadGrenade(notnull IEntity grenade)
	{
		EntityPrefabData prefabData = grenade.GetPrefabData();
		if (!prefabData)
			return;

		ResourceName prefab = prefabData.GetPrefabName();
		if (prefab == m_sGrenadePrefab && m_fInitSpeed > 0)
			return;

		m_sGrenadePrefab = prefab;

		float damping;
		ReadFlightModel(grenade, m_fInitSpeed, damping);
	}

	//------------------------------------------------------------------------------------------------
	//! Fly the grenade from start until it meets something or MAX_FLIGHT_TIME runs out, then draw it
	protected void Draw(vector start, vector velocity, vector eye)
	{
		BaseWorld world = m_Character.GetWorld();
		if (!world)
			return;

		vector position = start;
		vector gravityStep = Vector(0, -GRAVITY * STEP, 0);
		float dragStep = DRAG * STEP;
		bool landed;
		bool bounces;
		int count = 1;
		m_aPoints[0] = start;

		while (count < MAX_POINTS)
		{
			velocity = velocity * (1 - dragStep * velocity.Length()) + gravityStep;
			vector next = position + velocity * STEP;

			m_Trace.Start = position;
			m_Trace.End = next;
			float hit = world.TraceMove(m_Trace, null);
			if (hit < 1)
			{
				position = position + (next - position) * hit;
				m_aPoints[count] = position;
				count++;
				landed = true;

				// Walls and closed windows send the grenade back; flat ground lets it settle
				bounces = m_Trace.TraceNorm[1] < BOUNCE_NORMAL_UP;
				break;
			}

			position = next;
			m_aPoints[count] = position;
			count++;
		}

		BuildMesh(world, count, landed, bounces, eye);
	}

	//------------------------------------------------------------------------------------------------
	//! Put dots along the first count entries of m_aPoints and show them.
	//! Vertices are relative to the first point, where the entity is put.
	protected void BuildMesh(notnull BaseWorld world, int count, bool landed, bool bounces, vector eye)
	{
		if (count < 2)
		{
			Hide();
			return;
		}

		vector origin = m_aPoints[0];

		// A landing point further away than IMPACT_SHOW_DISTANCE is left unmarked
		if (landed && vector.DistanceSq(origin, m_aPoints[count - 1]) > IMPACT_SHOW_DISTANCE * IMPACT_SHOW_DISTANCE)
			landed = false;

		float length;
		for (int i = 1; i < count; i++)
		{
			length += vector.Distance(m_aPoints[i - 1], m_aPoints[i]);
		}

		float spacing = DOT_SPACING;
		if (length > spacing * MAX_DOTS)
			spacing = length / MAX_DOTS;

		// Leave room for the landing dot at the end
		float lastDot = length;
		if (landed)
			lastDot = length - spacing * 0.5;

		m_iVertexCount = 0;
		m_iIndexCount = 0;

		float nextDot = spacing;
		float walked;
		int dots;

		for (int j = 1; j < count; j++)
		{
			if (dots >= MAX_DOTS || nextDot > lastDot)
				break;

			vector from = m_aPoints[j - 1];
			vector segment = m_aPoints[j] - from;
			float segmentLength = segment.Length();
			if (segmentLength <= 0)
				continue;

			while (nextDot <= walked + segmentLength && nextDot <= lastDot && dots < MAX_DOTS)
			{
				AddDot(from + segment * ((nextDot - walked) / segmentLength), origin, eye, DOT_SIZE_BASE, DOT_SIZE_PER_METRE);
				dots++;
				nextDot += spacing;
			}

			walked += segmentLength;
		}

		// The dots along the path
		if (m_iVertexCount > 0 && m_Entity)
		{
			Resource resource = CreateMesh(MATERIAL);
			if (resource)
			{
				m_Entity.SetOrigin(origin);
				m_Entity.SetObject(resource.GetResource().ToMeshObject(), "");
				m_Entity.Update();
			}
			else
			{
				m_Entity.SetObject(null, "");
			}

			// The entity now holds the new mesh, so the previous one can go
			m_MeshResource = resource;
		}
		else if (m_Entity)
		{
			m_Entity.SetObject(null, "");
			m_MeshResource = null;
		}

		// The landing dot, red where the grenade will bounce off
		if (landed && m_ImpactEntity)
		{
			vector impact = m_aPoints[count - 1];
			m_iVertexCount = 0;
			m_iIndexCount = 0;
			AddDot(impact, impact, eye, IMPACT_SIZE_BASE, IMPACT_SIZE_PER_METRE);

			ResourceName material = MATERIAL;
			if (bounces)
				material = MATERIAL_BOUNCE;

			Resource impactResource = CreateMesh(material);
			if (impactResource)
			{
				m_ImpactEntity.SetOrigin(impact);
				m_ImpactEntity.SetObject(impactResource.GetResource().ToMeshObject(), "");
				m_ImpactEntity.Update();
				m_ImpactResource = impactResource;
			}
			else
			{
				HideImpact();
			}
		}
		else
		{
			HideImpact();
		}

		m_bShown = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Make a mesh from the dots now in the mesh arrays
	//! \return the mesh's resource, or null when it could not be made
	protected Resource CreateMesh(ResourceName material)
	{
		int numVertices[] = {m_iVertexCount};
		int numIndices[] = {m_iIndexCount};
		string materials[1] = {material};

		Resource resource = MeshObject.Create(1, numVertices, numIndices, materials, 0);
		if (!resource || !resource.IsValid())
			return null;

		MeshObject mesh = resource.GetResource().ToMeshObject();
		if (!mesh)
			return null;

		mesh.UpdateVerts(0, m_aVerts, m_aUVs);
		mesh.UpdateIndices(0, m_aIndices);
		return resource;
	}

	//------------------------------------------------------------------------------------------------
	//! Add one dot facing the camera to the mesh arrays
	protected void AddDot(vector centre, vector origin, vector eye, float sizeBase, float sizePerMetre)
	{
		vector view = centre - eye;
		vector across = view * vector.Up;
		if (across.LengthSq() < 0.000001)
			across = vector.Right;

		across.Normalize();
		vector upward = across * view;
		upward.Normalize();

		float radius = sizeBase + sizePerMetre * view.Length();
		across = across * radius;
		upward = upward * radius;

		vector local = centre - origin;
		int first = m_iVertexCount;

		for (int i = 0; i < DOT_CORNERS; i++)
		{
			m_aVerts[m_iVertexCount] = local + across * m_aCornerX[i] + upward * m_aCornerY[i];
			m_aUVs[m_iVertexCount * 2] = 0.5 + m_aCornerX[i] * 0.5;
			m_aUVs[m_iVertexCount * 2 + 1] = 0.5 + m_aCornerY[i] * 0.5;
			m_iVertexCount++;
		}

		// A fan of triangles from the first corner
		for (int t = 1; t < DOT_CORNERS - 1; t++)
		{
			m_aIndices[m_iIndexCount] = first;
			m_aIndices[m_iIndexCount + 1] = first + t;
			m_aIndices[m_iIndexCount + 2] = first + t + 1;
			m_iIndexCount += 3;
		}
	}
}

//------------------------------------------------------------------------------------
// The local entity the path's mesh is put on. It exists while the local player controls a
// character and passes its frame event to the preview.
//------------------------------------------------------------------------------------
[EntityEditorProps(category: "CRF/Character", description: "Carries the grenade trajectory preview mesh. Spawned by script.", dynamicBox: false)]
class CRF_GrenadeTrajectoryEntityClass : GenericEntityClass
{
}

class CRF_GrenadeTrajectoryEntity : GenericEntity
{
	//------------------------------------------------------------------------------------------------
	void CRF_GrenadeTrajectoryEntity(IEntitySource src, IEntity parent)
	{
		SetEventMask(EntityEvent.FRAME);
		SetFlags(EntityFlags.ACTIVE, true);
	}

	//------------------------------------------------------------------------------------------------
	override protected void EOnFrame(IEntity owner, float timeSlice)
	{
		CRF_GrenadeTrajectoryPreview.OnFrame(this);
	}
}

//------------------------------------------------------------------------------------
modded class SCR_CharacterControllerComponent
{
	//------------------------------------------------------------------------------------------------
	protected override void OnControlledByPlayer(IEntity owner, bool controlled)
	{
		super.OnControlledByPlayer(owner, controlled);
		CRF_GrenadeTrajectoryPreview.OnControlChanged(owner, controlled);
	}
}
