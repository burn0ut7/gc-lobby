//! Shared geometry for the setup, admin staging and announcement countdown layout.
class GC_CountdownHud
{
	static const float WIDTH = 250;

	//------------------------------------------------------------------------------------------------
	//! All boundary HUD cards share a width; label and time fill the row within its margins.
	static void Fit(Widget root, TextWidget timer)
	{
		TextWidget title = TextWidget.Cast(root.FindAnyWidget("StagingCountdownTitle"));
		float timerWidth, timerHeight;
		timer.GetTextSize(timerWidth, timerHeight);
		FrameSlot.SetAnchorMax(title, 0, 1);
		FrameSlot.SetSizeX(title, WIDTH - timerWidth - 20);
		title.SetDesiredFontSize(18);
		title.SetMinFontSize(8);
		FrameSlot.SetPosX(timer, -timerWidth - 6);
		FrameSlot.SetSizeX(timer, timerWidth);
		FrameSlot.SetSizeX(root.FindAnyWidget("StagingCountdownCard"), WIDTH);
	}
}

//! Per-presentation state. Audio follows the displayed clock and never schedules gameplay.
class GC_CountdownAudio
{
	protected int m_iLastSecond = -1;
	protected float m_fDeadline;
	static const ResourceName TICK = "{C2D00440CF05BC5D}Sounds/UI/Samples/Menu/UI_Menu_Respawn_Countdown.wav";
	static const ResourceName END = "{F68932B48D953299}Sounds/UI/Samples/Menu/UI_Menu_Respawn_Countdown_End.wav";

	void Update(Widget widget, float remaining)
	{
		if (!widget || !widget.IsVisibleInHierarchy() || remaining < 0)
		{
			Reset();
			return;
		}
		int second = Math.Ceil(remaining);
		if (second == m_iLastSecond)
			return;
		if (second >= 1 && second <= 3)
			Play(TICK);
		else if (second == 0 && m_iLastSecond > 0)
			Play(END);
		m_iLastSecond = second;
		m_fDeadline = GetGame().GetWorld().GetWorldTime() + remaining * 1000;
	}

	// Multiple visible views can show the same instant (for example, a setup HUD and an admin row).
	protected static float s_fLastTick = -1000;
	protected static float s_fLastEnd = -1000;

	protected AudioHandle Play(ResourceName sample)
	{
		float now = GetGame().GetWorld().GetWorldTime();
		float last = s_fLastTick;
		if (sample == END)
			last = s_fLastEnd;
		if (now >= last && now - last < 200)
			return AudioHandle.Invalid;
		if (sample == END)
			s_fLastEnd = now;
		else
			s_fLastTick = now;
		return GC_AdminMessagePopupComponent.PlayNotificationSound(sample);
	}

	//! HUD owners also close on cancellation or loss of eligibility, often before zero is drawn.
	void Close(Widget widget)
	{
		if (m_iLastSecond > 0 && GetGame().GetWorld().GetWorldTime() >= m_fDeadline)
			Update(widget, 0);
		Reset();
	}

	void Reset()
	{
		m_iLastSecond = -1;
	}
}
