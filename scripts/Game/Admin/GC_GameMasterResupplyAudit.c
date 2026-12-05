//! The native resupply action finishes asynchronously and has no public result event.
//! Associate a fresh native spawn callback with its GM dispatch for one audit per action.
class GC_GameMasterResupplyAudit
{
	static ref GC_GameMasterResupplyAudit s_Dispatch;
	protected SCR_EditorManagerEntity m_Editor;
	protected SCR_PlayerController m_Controller;
	protected GC_LobbyManager m_Lobby;
	protected bool m_bLogged;

	void GC_GameMasterResupplyAudit(SCR_EditorManagerEntity editor, SCR_PlayerController controller)
	{
		m_Editor = editor;
		m_Controller = controller;
		m_Lobby = GC_LobbyManager.GetManager();
	}

	void OnSupplied(IEntity entity)
	{
		if (m_bLogged || !m_Controller || GC_LobbyManager.GetManager() != m_Lobby
			|| GC_GameMasterAudit.GetOwner(m_Editor) != m_Controller || !entity || entity.IsDeleted())
			return;
		m_bLogged = true;
		GC_AdminActionLogger.Log(m_Controller.GetPlayerId(), "gm-resupply", "entity=" + GC_AdminGearAudit.Entity(entity), "applied",
			targetLabel: GC_GameMasterAudit.TargetLabel(entity));
	}
}

modded class SCR_ResupplyMagazinesCallback
{
	protected ref GC_GameMasterResupplyAudit m_GC_Supply;
	protected bool m_bGC_Started;
	protected bool m_bGC_InitialCall;

	override void Start()
	{
		if (!Replication.IsServer() || !GC_LobbyManager.GetManager())
		{
			super.Start();
			return;
		}
		if (!m_bGC_Started)
			m_GC_Supply = GC_GameMasterResupplyAudit.s_Dispatch;
		else if (m_GC_Supply != GC_GameMasterResupplyAudit.s_Dispatch)
			m_GC_Supply = null;
		m_bGC_Started = true;
		m_bGC_InitialCall = true;
		super.Start();
	}

	override protected void OnComplete()
	{
		// Start calls OnComplete to dispatch the first item. Subsequent invocations
		// come from the inventory operation callback after an item actually spawns.
		bool completed = !m_bGC_InitialCall && m_LastTargetStorage;
		m_bGC_InitialCall = false;
		if (completed && m_GC_Supply && m_Manager)
			m_GC_Supply.OnSupplied(m_Manager.GetOwner());
		super.OnComplete();
	}
}
