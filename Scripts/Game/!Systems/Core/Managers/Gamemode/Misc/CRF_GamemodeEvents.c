//------------------------------------------------------------------------------------------------
// CRF_GamemodeEvents: named server-side events that game modes raise and other components listen to
// (CRF_LeaderRespawnWaveComponent turns them into respawn waves).
//   OnEvent(string eventName, FactionKey side)
// side is the faction the event is for; empty means every side.
// A mission script can raise its own: CRF_GamemodeEvents.Fire("BridgeBlown");
//------------------------------------------------------------------------------------------------
class CRF_GamemodeEvents
{
	static const string CACHE_DESTROYED = "CacheDestroyed";			//!< Cache Hunt: a cache was destroyed
	static const string OBJECTIVE_FALLEN = "ObjectiveFallen";		//!< Objective Chain: an objective was taken
	static const string ZONE_CLEARED = "ZoneCleared";				//!< Rush: a zone was cleared
	static const string TASK_COMPLETED = "TaskCompleted:";			//!< Task Creator: followed by the task's label; side = who completed it

	protected static ref ScriptInvoker s_OnEvent = new ScriptInvoker();

	static ScriptInvoker GetOnEvent()
	{
		return s_OnEvent;
	}

	static void Fire(string eventName, FactionKey side = "")
	{
		s_OnEvent.Invoke(eventName, side);
	}
}
