class CRF_GamemodeEvents
{
	static const string CACHE_DESTROYED = "CacheDestroyed";
	static const string OBJECTIVE_FALLEN = "ObjectiveFallen";
	static const string ZONE_CLEARED = "ZoneCleared";
	static const string TASK_COMPLETED = "TaskCompleted:";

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
