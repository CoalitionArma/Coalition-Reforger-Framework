//------------------------------------------------------------------------------------------------
//! Vanilla RemoveUnauthorizedAssignees removes assignees from the list it is looping over. With more
//! than one assignee to drop (every assignee of a finished task fails CanTaskBeAssignedTo), the loop
//! reads past the shortened list and throws "NULL pointer to instance. Variable 'assignee'", which
//! also cuts short the faction change that triggered it. CRF_ObjectiveTasks.AutoAssign puts a whole
//! side on one task, so it happens every round. Same checks here, over a copy of the list.
modded class SCR_Task : GenericEntity
{
	//------------------------------------------------------------------------------------------------
	override protected void RemoveUnauthorizedAssignees()
	{
		if (!m_TaskSystem)
			return;

		array<ref SCR_TaskExecutor> assignees = GetTaskAssignees();
		if (!assignees || assignees.IsEmpty())
			return;

		array<ref SCR_TaskExecutor> snapshot = {};
		foreach (SCR_TaskExecutor assignee : assignees)
		{
			if (assignee)
				snapshot.Insert(assignee);
		}

		foreach (SCR_TaskExecutor assignee : snapshot)
		{
			if (!m_TaskSystem.CanTaskBeAssignedTo(this, assignee))
				RemoveTaskAssignee(assignee);
		}
	}
}
