modded enum ChimeraMenuPreset
{
	CRF_FortifyMenu
}

//------------------------------------------------------------------------------------------------
class CRF_FortifyMenuRowButton : SCR_ButtonComponent
{
	int m_iObject = -1;
	int m_iCost;
}

//------------------------------------------------------------------------------------------------
//! Object list of the fortify hammer, opened by CRF_FortifyToolComponent.ActivateAction. Rows come
//! from CRF_FortifyManagerComponent; a row click closes the menu and calls SelectObject on the tool.
//! VariantButton toggles CRF_FortifyToolComponent's green flag (objects with m_sGreenPrefab).
class CRF_FortifyMenu : ChimeraMenuBase
{
	protected static const ResourceName ROW_LAYOUT = "{C0A11F0271F1B002}UI/layouts/Menus/Fortify/CRF_FortifyMenuRow.layout";

	protected static CRF_FortifyToolComponent s_Tool;
	protected static CRF_FortifyMenu s_Open;

	// Hover/press feedback and entrance animation - see COA_UIPolish
	protected ref COA_MenuPolish m_UIPolish;

	protected InputManager m_InputManager;
	protected CRF_FortifyManagerComponent m_Manager;
	protected int m_iBudgetIndex = -1;
	protected TextWidget m_wBudget;
	protected TextWidget m_wVariantText;
	protected ref array<Widget> m_aRows = {};
	protected ref array<CRF_FortifyMenuRowButton> m_aButtons = {};

	//------------------------------------------------------------------------------------------------
	static void Open(notnull CRF_FortifyToolComponent tool)
	{
		s_Tool = tool;
		GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.CRF_FortifyMenu);
	}

	//------------------------------------------------------------------------------------------------
	//! Close the menu if it is up (fortifying ended while it was open)
	static void CloseOpen()
	{
		if (s_Open)
			s_Open.Close();
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen()
	{
		s_Open = this;
		m_InputManager = GetGame().GetInputManager();
		m_Manager = CRF_FortifyManagerComponent.GetInstance();

		Widget root = GetRootWidget();
		m_wBudget = TextWidget.Cast(root.FindAnyWidget("BudgetText"));

		if (!m_Manager)
			return;

		m_iBudgetIndex = m_Manager.FindLocalBudget();
		Populate(root.FindAnyWidget("ObjectList"));
		SetupVariantButton(root);

		m_Manager.GetOnBudgetChanged().Insert(OnBudgetChanged);
		RefreshBudget();

		m_UIPolish = new COA_MenuPolish(root, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void Populate(Widget list)
	{
		if (!list)
			return;

		WorkspaceWidget workspace = GetGame().GetWorkspace();
		for (int i = 0, count = m_Manager.GetObjectCount(); i < count; i++)
		{
			CRF_FortifyObject object = m_Manager.GetObject(i);
			if (!object)
				continue;

			Widget row = workspace.CreateWidgets(ROW_LAYOUT, list);
			if (!row)
				continue;

			TextWidget costText = TextWidget.Cast(row.FindAnyWidget("CostText"));
			if (costText)
				costText.SetText(object.m_iCost.ToString());

			TextWidget detailText = TextWidget.Cast(row.FindAnyWidget("DetailText"));
			if (detailText)
			{
				// Build time as it is when the menu opens
				string detail;
				int buildSeconds = Math.Ceil(m_Manager.GetBuildTime(i));
				if (buildSeconds > 0)
					detail = string.Format("Builds in %1 s", buildSeconds);

				if (object.m_iLimit > 0)
				{
					if (!detail.IsEmpty())
						detail += "  |  ";

					detail += string.Format("Up to %1 per side", object.m_iLimit);
				}

				detailText.SetText(detail);
			}

			Widget buttonWidget = row.FindAnyWidget("RowButton");
			if (!buttonWidget)
				continue;

			CRF_FortifyMenuRowButton button = CRF_FortifyMenuRowButton.Cast(buttonWidget.FindHandler(CRF_FortifyMenuRowButton));
			if (!button)
				continue;

			button.m_iObject = i;
			button.m_iCost = object.m_iCost;
			button.m_OnClicked.Insert(OnRowClicked);

			m_aRows.Insert(row);
			m_aButtons.Insert(button);
			RefreshRowLook(row, i);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Name and thumbnail of a row, in the look the switch is set to
	protected void RefreshRowLook(Widget row, int objectIndex)
	{
		ResourceName image;
		string name = m_Manager.GetObjectName(objectIndex, image, CRF_FortifyToolComponent.IsGreen());

		TextWidget nameText = TextWidget.Cast(row.FindAnyWidget("NameText"));
		if (nameText)
			nameText.SetText(name);

		// Game Master thumbnail when the prefab has one, a rendered preview of the prefab otherwise
		ImageWidget thumb = ImageWidget.Cast(row.FindAnyWidget("Thumb"));
		if (thumb)
		{
			thumb.SetVisible(!image.IsEmpty());
			if (!image.IsEmpty())
				thumb.LoadImageTexture(0, image);
		}

		ItemPreviewWidget preview = ItemPreviewWidget.Cast(row.FindAnyWidget("Preview3D"));
		if (!preview)
			return;

		preview.SetVisible(image.IsEmpty());
		if (!image.IsEmpty())
			return;

		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return;

		ItemPreviewManagerEntity previewManager = world.GetItemPreviewManager();
		if (previewManager)
			previewManager.SetPreviewItemFromPrefab(preview, m_Manager.GetObjectPreviewPrefab(objectIndex, CRF_FortifyToolComponent.IsGreen()));
	}

	//------------------------------------------------------------------------------------------------
	//! The tan / green switch: only there when an object has a green look
	protected void SetupVariantButton(Widget root)
	{
		Widget buttonWidget = root.FindAnyWidget("VariantButton");
		if (!buttonWidget)
			return;

		if (!m_Manager.HasGreenObjects())
		{
			buttonWidget.SetVisible(false);
			return;
		}

		m_wVariantText = TextWidget.Cast(root.FindAnyWidget("VariantText"));

		SCR_ButtonBaseComponent button = SCR_ButtonBaseComponent.Cast(buttonWidget.FindHandler(SCR_ButtonBaseComponent));
		if (button)
			button.m_OnClicked.Insert(OnVariantClicked);

		RefreshVariantText();
	}

	//------------------------------------------------------------------------------------------------
	protected void OnVariantClicked(SCR_ButtonBaseComponent clicked)
	{
		CRF_FortifyToolComponent.SetGreen(!CRF_FortifyToolComponent.IsGreen());
		RefreshVariantText();

		// Runs on the click only
		foreach (int i, CRF_FortifyMenuRowButton button : m_aButtons)
		{
			RefreshRowLook(m_aRows[i], button.m_iObject);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void RefreshVariantText()
	{
		if (!m_wVariantText)
			return;

		if (CRF_FortifyToolComponent.IsGreen())
			m_wVariantText.SetText("LOOK: GREEN");
		else
			m_wVariantText.SetText("LOOK: STANDARD");
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBudgetChanged(int budgetIndex, int points)
	{
		if (budgetIndex == m_iBudgetIndex)
			RefreshBudget();
	}

	//------------------------------------------------------------------------------------------------
	//! Budget line, and objects the side cannot afford greyed out. Runs when the budget changes.
	protected void RefreshBudget()
	{
		int left = m_Manager.GetBudgetLeft(m_iBudgetIndex);

		if (m_wBudget)
			m_wBudget.SetText(string.Format("Side budget remaining: %1 points", left));

		foreach (int i, CRF_FortifyMenuRowButton button : m_aButtons)
		{
			bool affordable = button.m_iCost <= left;
			button.SetEnabled(affordable);
			if (affordable)
				m_aRows[i].SetOpacity(1);
			else
				m_aRows[i].SetOpacity(0.4);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnRowClicked(SCR_ButtonBaseComponent clicked)
	{
		CRF_FortifyMenuRowButton button = CRF_FortifyMenuRowButton.Cast(clicked);
		if (!button || !m_Manager)
			return;

		if (button.m_iCost > m_Manager.GetBudgetLeft(m_iBudgetIndex))
			return;

		CRF_FortifyToolComponent tool = s_Tool;
		int object = button.m_iObject;
		Close();

		if (tool)
			tool.SelectObject(object);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuUpdate(float tDelta)
	{
		if (m_UIPolish)
			m_UIPolish.Update(tDelta);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusLost()
	{
		m_InputManager.RemoveActionListener(UIConstants.MENU_ACTION_OPEN, EActionTrigger.DOWN, Close);
		#ifdef WORKBENCH
			m_InputManager.RemoveActionListener(UIConstants.MENU_ACTION_OPEN_WB, EActionTrigger.DOWN, Close);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuFocusGained()
	{
		m_InputManager.AddActionListener(UIConstants.MENU_ACTION_OPEN, EActionTrigger.DOWN, Close);
		#ifdef WORKBENCH
			m_InputManager.AddActionListener(UIConstants.MENU_ACTION_OPEN_WB, EActionTrigger.DOWN, Close);
		#endif
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		super.OnMenuClose();

		if (s_Open == this)
			s_Open = null;

		s_Tool = null;

		if (m_Manager)
			m_Manager.GetOnBudgetChanged().Remove(OnBudgetChanged);

		if (m_UIPolish)
		{
			m_UIPolish.Cleanup();
			m_UIPolish = null;
		}
	}
}
