//! Limit visibility, tracing and widget styling to 30 passes per second. Keep camera tracking at render rate.
[BaseContainerProps()]
class GC_FriendliesNameTagRuleset : SCR_NameTagRulesetFriendlies
{
	protected static const float PASS_INTERVAL = 1.0 / 30.0;
	protected float m_fTimeToPass;
	protected float m_fTimeSincePass;
	protected bool m_bPIPActive;

	//------------------------------------------------------------------------------------------------
	override void Update(float timeSlice, array<ref SCR_NameTagData> nameTags, SCR_NameTagData nameTagPlayer)
	{
		if (!nameTagPlayer || nameTags.Count() <= 1)
		{
			m_aCandidateTags.Clear();
			m_fTimeSincePass = 0;
			m_fTimeToPass = 0;
			return;
		}

		m_fTimeSincePass += timeSlice;
		m_fTimeToPass -= timeSlice;

		// Optics have their own projection and scope masking. Let the engine update them each frame.
		bool pip = SCR_2DPIPSightsComponent.IsPIPActive();
		if (m_fTimeToPass <= 0 || pip || m_bPIPActive || nameTagPlayer != m_CurrentPlayerTag)
		{
			m_bPIPActive = pip;
			super.Update(m_fTimeSincePass, nameTags, nameTagPlayer);
			m_fTimeSincePass = 0;
			m_fTimeToPass = Math.Clamp(m_fTimeToPass + PASS_INTERVAL, 0, PASS_INTERVAL);
			return;
		}

		foreach (SCR_NameTagData tag : m_aCandidateTags)
		{
			if (!tag || !tag.m_Entity || !tag.m_NameTagWidget || !tag.m_NameTagWidget.IsVisible())
				continue;

			vector screen = m_Workspace.ProjWorldToScreen(tag.m_vTagWorldPos, m_World);
			if (screen[2] <= 0)
			{
				// A widget projected behind the camera can otherwise appear mirrored for one frame.
				FrameSlot.SetPos(tag.m_NameTagWidget, -10000, -10000);
				continue;
			}

			FrameSlot.SetPos(tag.m_NameTagWidget, screen[0], screen[1]);
		}
	}

	// The update already resolved the active camera mode for every tag in this pass.
	override protected void CalculateScreenPos(SCR_NameTagData data)
	{
		if (m_bPIPActive)
		{
			super.CalculateScreenPos(data);
			return;
		}

		data.m_vTagScreenPos = m_Workspace.ProjWorldToScreen(data.m_vTagWorldPos, m_World);
	}
}
