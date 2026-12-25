// coptest.inc -- Forge : les essais du copilote (--selftest), sans Claude : ses outils appelés comme il les appelle.
//
// MIT License -- Copyright (c) 2026 Stéphane Wegener.

bool copCall (const char *tool, const std::string &args, std::string &text)
{
	json::Doc d;
	d.parse (args.c_str ());
	return g_copHost.call (tool, d.root (), text);
}

void copilotTests ()
{
	std::string t;
	bool alone = false;
	json::Writer w (false);
	g_copHost.list (w);
	json::Doc d;
	int n = 0, good = 0;
	if (d.parse (w.data ()))
		for (const json::Value *v = d.root ().first (); v; v = v->next) n++, good += (*v)["name"].asStr ("")[0] && !strcmp ((*v)["inputSchema"]["type"].asStr (""), "object");
	check ("copilote : la liste des outils se relit", n == (int) (sizeof TOOLS / sizeof *TOOLS) + 1 && good == n, std::to_string (n) + " outils");
	std::string sys = g_copHost.system ();
	check ("copilote : ses consignes ont la compétence de Forge", sys.find ("get_body_topology") != std::string::npos && sys.find ("forge_") == std::string::npos && sys.find ("## 1.") == std::string::npos, std::to_string (sys.size ()) + " octets");

	// un message : trois changements et un refus, une seule étape d'annulation
	const double v0 = totalVolume ();
	const size_t u0 = g_undo.size (), f0 = g_doc.feats.size ();
	g_copHost.turn (true);
	bool a = copCall ("add_box", "{\"origin\":[200,0,0],\"width\":20,\"depth\":20,\"height\":10}", t);
	int body = -1;
	for (size_t i = 0; i < g_doc.bodies.size (); i++) if (!g_doc.bodies[i].shape.IsNull ()) body = (int) i;
	std::string B = std::to_string (body);
	bool b = copCall ("add_box", "{\"origin\":[200,0,10],\"width\":10,\"depth\":10,\"height\":5,\"operation\":\"join\",\"body\":" + B + "}", t);
	bool c = copCall ("set_parameter", "{\"name\":\"essai\",\"expression\":\"4\"}", t);
	bool r = copCall ("fillet", "{\"body\":" + B + ",\"edges\":[0],\"radius\":500}", t);
	check ("copilote : trois changements, un refus", a && b && c && !r && g_doc.feats.size () == f0 + 2, t);
	check ("copilote : le volume ajouté (4,5 cm³)", std::fabs (totalVolume () - v0 - 4.5) < 0.001, cm3 (totalVolume () - v0));
	n = copJoinUndo (g_copTurns, alone);
	check ("copilote : un message, une étape d'annulation", n == 3 && alone && g_undo.size () == u0 + 1, std::to_string (n) + " changements");
	undo (false);
	check ("copilote : Ctrl+Z retire tout le message", std::fabs (totalVolume () - v0) < 1e-6 && g_doc.feats.size () == f0 && g_undo.size () == u0, cm3 (totalVolume ()));
	undo (true);
	check ("copilote : rétablir le remet", std::fabs (totalVolume () - v0 - 4.5) < 0.001, cm3 (totalVolume () - v0));

	// un document neuf, annulé : la pièce et son nom reviennent
	const std::string nm = g_doc.name;
	const double v1 = totalVolume ();
	g_copHost.turn (true);
	bool p1 = copCall ("set_parameter", "{\"name\":\"essai\",\"expression\":\"5\"}", t), p2 = copCall ("new_document", "{\"name\":\"Neuf\"}", t);
	copJoinUndo (g_copTurns, alone);
	bool neuf = g_doc.name == "Neuf" && g_doc.feats.empty ();
	undo (false);
	check ("copilote : un document neuf s'annule, le nom avec", p1 && p2 && neuf && g_doc.name == nm && std::fabs (totalVolume () - v1) < 1e-6, g_doc.name);

	// ce qu'il n'annule pas ; ce qu'il a fait, si
	g_copHost.turn (true);
	const size_t f1 = g_doc.feats.size ();
	bool no = copCall ("undo", "{}", t);
	bool ad = copCall ("add_cylinder", "{\"origin\":[250,0,0],\"diameter\":10,\"height\":10}", t), un = copCall ("undo", "{}", t);
	bool no2 = copCall ("undo", "{\"steps\":1}", t);
	check ("copilote : il n'annule que son message", !no && ad && un && !no2 && g_doc.feats.size () == f1, t);

	// une face désignée est retrouvée après un changement ailleurs, et dite changée quand c'est elle
	std::vector<FaceDesc> fs;
	describeFaces (g_doc.bodies[body], fs);
	int top = -1;
	for (auto &f : fs) if (f.planar && f.normal[2] > 0.9 && std::fabs (f.center[2] - 15) < 1e-6) top = f.index;
	Pick k;
	k.body = body, k.face = top;
	select (k);
	auto sel = copSelection ();
	std::string s0 = sel.size () == 1 ? copDescribe (sel[0]) : "";
	copCall ("add_box", "{\"origin\":[200,30,0],\"width\":4,\"depth\":50,\"height\":4,\"operation\":\"join\",\"body\":" + B + "}", t);
	std::string s1 = sel.size () == 1 ? copDescribe (sel[0]) : "";
	describeFaces (g_doc.bodies[body], fs);
	bool found = s1.find (", face ") != std::string::npos && s1.find ("a changé") == std::string::npos;
	copCall ("push_pull", "{\"body\":" + B + ",\"face\":" + s1.substr (s1.find (", face ") == std::string::npos ? 0 : s1.find (", face ") + 7, 3) + ",\"distance\":2}", t);
	std::string s2 = sel.size () == 1 ? copDescribe (sel[0]) : "";
	check ("copilote : la face désignée est retrouvée", top >= 0 && found && s2.find ("a changé") != std::string::npos, s0 + " -> " + s1);

	// la capture, sans bouger la vue ; l'export, jamais par-dessus
	Camera cam = g_view.cam;
	bool shot = copCall ("screenshot", "{\"view\":\"top\",\"max_width\":320}", t);
	check ("copilote : une capture laisse la vue en place", shot && g_copHost.image.size () > 1000 && g_view.cam == cam, std::to_string (g_copHost.image.size ()) + " octets");
	unlink ("/tmp/forge-cop.stl");
	bool e1 = copCall ("export", "{\"path\":\"/tmp/forge-cop.stl\"}", t), e2 = copCall ("export", "{\"path\":\"/tmp/forge-cop.stl\"}", t);
	unlink ("/tmp/forge-cop.stl");
	check ("copilote : l'export n'écrase rien", e1 && !e2, t);

	// une question arrête les outils jusqu'à la réponse
	const size_t m0 = g_talk.msgs.size ();
	bool q = copCall ("ask_question", "{\"question\":\"Quelle vis ?\",\"choices\":[\"M3\",\"M4\"]}", t), after = copCall ("get_document", "{}", t);
	bool said = g_talk.msgs.size () == m0 + 1;
	g_copHost.turn (true);
	check ("copilote : une question arrête les outils", q && !after && said && copCall ("get_document", "{}", t), "");
	copJoinUndo (g_copTurns - 1, alone);
	copNewDoc ();
	select (Pick ());

	// la colonne : le copilote, une commande la reprend, puis le copilote revient
	copShow (true);
	int m1 = g_panelMode, w1 = VW;
	cmdStart (T_BOX);
	panelUpdate ();
	int m2 = g_panelMode;
	cmdKey (0x29, 0);
	panelUpdate ();
	int m3 = g_panelMode;
	copShow (false);
	check ("copilote : une commande reprend la colonne, puis la rend", m1 == 1 && m2 == 2 && m3 == 1 && g_panelMode == 0 && w1 <= VW, std::to_string (m1) + std::to_string (m2) + std::to_string (m3) + std::to_string (g_panelMode));
}
