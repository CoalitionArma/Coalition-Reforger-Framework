class CRF_GamemodeEvents
{
	static const string CACHE_DESTROYED = "CacheDestroyed";
	static const string OBJECTIVE_FALLEN = "ObjectiveFallen";
	static const string ZONE_CLEARED = "ZoneCleared";
	static const string TASK_COMPLETED = "TaskCompleted:";

	protected static ref ScriptInvoker s_Lazy_s_OnEvent;
	//! Created on first use: a static initialiser that runs code counts against the Game module's shared static-init budget
	protected static ScriptInvoker s_OnEvent()
	{
		if (!s_Lazy_s_OnEvent)
		{
			s_Lazy_s_OnEvent = new ScriptInvoker();
		}
		return s_Lazy_s_OnEvent;
	}

	static ScriptInvoker GetOnEvent()
	{
		return s_OnEvent();
	}

	static void Fire(string eventName, FactionKey side = "")
	{
		s_OnEvent().Invoke(eventName, side);
	}
}
