class UTR_Storm
{
	static const string STATE = "Heavy Thunderstorm";
	static const float TRANSITION_HOURS = 5.0 / 60.0;

	protected float m_fDelayMs;
	protected float m_fLiveAt = -1;
	protected bool m_bStarted;

	static bool ShouldStart(bool roundLive, bool alreadyStarted, float msSinceLive, float delayMs)
	{
		return roundLive && !alreadyStarted && msSinceLive >= delayMs;
	}

	static float DelayMs(int delayMinutes, int cliSeconds)
	{
		if (cliSeconds > 0)
			return cliSeconds * 1000.0;
		return delayMinutes * 60000.0;
	}

	void UTR_Storm(int delayMinutes)
	{
		if (delayMinutes <= 0)
		{
			Print("[UTR] storm disabled: delay is 0 minutes or less");
			return;
		}

		string value;
		int seconds;
		if (System.GetCLIParam("utrStormDelaySeconds", value))
			seconds = value.ToInt();
		if (seconds > 0)
			Print(string.Format("[UTR] storm delay overridden by CLI: %1 s", seconds));
		m_fDelayMs = DelayMs(delayMinutes, seconds);
	}

	void Tick(bool roundLive)
	{
		if (m_bStarted || m_fDelayMs <= 0 || !roundLive)
			return;

		float now = GetGame().GetWorld().GetWorldTime();
		if (m_fLiveAt < 0)
		{
			m_fLiveAt = now;
			Print(string.Format("[UTR] storm armed: %1 in %2 s", STATE, m_fDelayMs / 1000));
		}

		float elapsed = now - m_fLiveAt;
		if (ShouldStart(roundLive, m_bStarted, elapsed, m_fDelayMs))
		{
			m_bStarted = true;
			Apply(elapsed);
		}
	}

	static TimeAndWeatherManagerEntity GetWeatherManager()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return null;
		return world.GetTimeAndWeatherManager();
	}

	static bool HasStorm(TimeAndWeatherManagerEntity manager, array<string> names)
	{
		array<ref WeatherState> states = {};
		manager.GetWeatherStatesList(states);
		foreach (WeatherState state : states)
		{
			if (state)
				names.Insert(state.GetStateName());
		}
		return names.Contains(STATE);
	}

	protected void Apply(float elapsed)
	{
		TimeAndWeatherManagerEntity manager = GetWeatherManager();
		if (!manager)
		{
			Print("[UTR] storm not started: no weather manager for " + STATE, LogLevel.ERROR);
			return;
		}
		array<string> names = {};
		if (!HasStorm(manager, names))
		{
			Print(string.Format("[UTR] storm not started: missing %1; states found: [%2]", STATE, string.Join(", ", names, true)), LogLevel.ERROR);
			return;
		}

		manager.ForceWeatherTo(true, STATE, TRANSITION_HOURS);
		WeatherState current = manager.GetCurrentWeatherState();
		string currentName = "unknown";
		if (current)
			currentName = current.GetStateName();
		int minutes = elapsed / 60000;
		int seconds = elapsed / 1000;
		seconds = seconds % 60;
		Print(string.Format("[UTR] storm started: %1 at %2:%3, transition %4 in-game min, current state %5", STATE, minutes.ToString(2), seconds.ToString(2), TRANSITION_HOURS * 60, currentName));
	}
}
