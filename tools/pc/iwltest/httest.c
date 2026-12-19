/* httest.c (inclus par iwltest.c) : au-delà de 802.11a/g (src/svc/iwl/ht.c) : éléments HT, VHT et WMM d'une
 * balise, choix du lien (mode, largeur, canal central, position du primaire comme iwl_mvm_get_ctrl_pos),
 * éléments de la demande d'association, commande TLC v4, débits, trames ADDBA/DELBA, réordonnancement
 * (cas de iwl_mvm_reorder : trou, libération par NSSN, FRAME_RELEASE, trame ancienne, fin de session). */

static u8 ro_seen[64];
static int ro_nseen;

static void ro_collect(const u8 *eth, u32 len)
{
	if (ro_nseen < 64 && len)
		ro_seen[ro_nseen] = eth[0];
	ro_nseen++;
}

static u32 rdata(u16 sn, u16 nssn, int old)
{
	return (u32)nssn | ((u32)sn << 12) | (5u << 24) | (old ? 0x80000000u : 0);
}

static void test_ht(void)
{
	/* une balise de point d'accès 802.11ac, canal 36, 80 MHz (centre 42), WMM avec paramètres */
	u8 h[24], body[200];
	memset(h, 0, sizeof h);
	put16(h, 0x0080);
	unhex("aabbccddeeff", h + 16);
	u32 o = 12;
	memset(body, 0, sizeof body);
	put16(body + 8, 100);
	put16(body + 10, 0x0011);
	/* (identifiant, contenu ; la longueur est comptée ici) */
	static const struct {
		u8 id, n;
		const char *hex;
	} ies[] = {
		{0, 0, "6d61697a"},                         /* SSID « maiz » */
		{1, 0, "8c129824b048606c"},                 /* débits */
		{45, 21, "ef0917ffff"},                     /* HT : cap 09ef, A-MPDU 17, MCS 0-15 (+ 21 octets nuls) */
		{61, 18, "24050400"},                       /* HT op : 36, secondaire au-dessus, 40 MHz (+ 18 nuls) */
		{191, 0, "b259820ffaff0000faff0020"},       /* VHT : cap 0f8259b2, MCS 0-9 sur 2 flux */
		{192, 0, "012a000000"},                     /* VHT op : 80 MHz, centre 42 */
		{221, 0, "0050f2020101800003a4000027a4000042435e0062322f00"}, /* WMM : paramètres */
	};
	for (u32 i = 0; i < sizeof ies / sizeof ies[0]; i++) {
		u32 l = (u32)strlen(ies[i].hex) / 2;
		body[o] = ies[i].id;
		body[o + 1] = (u8)(l + ies[i].n);
		unhex(ies[i].hex, body + o + 2);
		memset(body + o + 2 + l, 0, ies[i].n);
		o += 2 + l + ies[i].n;
	}
	struct bss b;
	CHECK(parse_beacon(h, body, o, 36, -60, &b) == 1, "balise ac");
	CHECK(b.ht && b.ht_cap == 0x09ef && b.ht_ampdu == 0x17 && b.ht_mcs[0] == 0xff && b.ht_mcs[1] == 0xff, "HT cap");
	CHECK(b.ht_op && b.ht_op_sec == 5 && b.channel == 36, "HT op (secondaire au-dessus, 40 MHz)");
	CHECK(b.vht && b.vht_cap == 0x0f8259b2 && b.vht_rx_mcs == 0xfffa, "VHT cap");
	CHECK(b.vht_op && b.vht_op_width == 1 && b.vht_seg0 == 42, "VHT op");
	CHECK(b.wmm && b.wmm_params && b.wmm_ac[0][0] == 0x03 && b.wmm_ac[0][1] == 0xa4 && b.wmm_ac[1][0] == 0x27 &&
		      b.wmm_ac[2][0] == 0x42 && le16(b.wmm_ac[2] + 2) == 94 && b.wmm_ac[3][0] == 0x62 && le16(b.wmm_ac[3] + 2) == 47,
	      "WMM : paramètres par ACI");

	struct link_conf lc;
	u32 all = 7;
	link_choose(&b, LM_VHT, LW_80, all, &lc);
	CHECK(lc.mode == LM_VHT && lc.wmm && lc.width == LW_80 && lc.center == 42 && lc.ctrl_pos == 1 && lc.nss == 2,
	      "lien VHT 80 MHz (centre %u, position %x, %d flux)", lc.center, lc.ctrl_pos, lc.nss);
	CHECK(lc.agg_size == 7 && lc.dens == 5 && lc.sgi == 7 && lc.ldpc && lc.stbc, "agrégation, SGI, LDPC, STBC");
	CHECK(lc.ht_rates[0] == 0x3ff && lc.ht_rates[1] == 0x3ff && lc.non_ht == 0xff0, "MCS 0-9 sur 2 flux, a/g");
	CHECK(link_max_mbps(&lc) == 866, "866 Mb/s au plus (%u)", link_max_mbps(&lc));
	CHECK(!strcmp(link_name(&lc), "VHT 80 MHz"), "nom du lien");
	struct bss b2 = b;
	b2.channel = 44;
	link_choose(&b2, LM_VHT, LW_80, all, &lc);
	CHECK(lc.center == 42 && lc.ctrl_pos == 4, "primaire 44 : position 4 (%x)", lc.ctrl_pos);
	b2.channel = 48;
	link_choose(&b2, LM_VHT, LW_80, all, &lc);
	CHECK(lc.ctrl_pos == 5, "primaire 48 : position 5 (%x)", lc.ctrl_pos);
	link_choose(&b, LM_VHT, LW_80, 3, &lc);
	CHECK(lc.width == LW_40 && lc.center == 38 && lc.ctrl_pos == 0, "80 MHz interdit : 40 MHz (centre %u)", lc.center);
	link_choose(&b, LM_HT, LW_80, all, &lc);
	CHECK(lc.mode == LM_HT && lc.width == LW_40 && lc.ht_rates[0] == 0xff && lc.ht_rates[1] == 0xff, "norme=n : HT 40 MHz");
	link_choose(&b, LM_VHT, LW_20, all, &lc);
	CHECK(lc.width == LW_20 && lc.ht_rates[0] == 0x1ff && lc.sgi == 1, "largeur=20 : pas de MCS 9, SGI 20 seul");
	link_choose(&b, LM_AG, LW_80, all, &lc);
	CHECK(lc.mode == LM_AG && !lc.wmm, "norme=ag");
	b2 = b;
	b2.wmm = 0;
	link_choose(&b2, LM_VHT, LW_80, all, &lc);
	CHECK(lc.mode == LM_AG, "sans WMM : ni HT ni VHT (comme mac80211)");
	b2 = b;
	b2.channel = 6;
	link_choose(&b2, LM_VHT, LW_80, all, &lc);
	CHECK(lc.mode == LM_HT && lc.width == LW_20, "2,4 GHz : HT 20 MHz");
	b2 = b;
	b2.vht_rx_mcs = 0xfffd; /* un flux, MCS 0-8 */
	link_choose(&b2, LM_VHT, LW_80, all, &lc);
	CHECK(lc.nss == 1 && lc.ht_rates[0] == 0x1ff && lc.ht_rates[1] == 0, "un flux, MCS 0-8");

	/* demande d'association : HT (28), VHT (14), WMM (9) */
	link_choose(&b, LM_VHT, LW_80, all, &lc);
	u8 ie[80];
	u32 n = ht_assoc_ies(ie, &b, &lc);
	CHECK(n == 51, "éléments HT/VHT/WMM (%u octets)", n);
	CHECK(hexeq(ie, 28, "2d1a" "ed11" "17" "ffff" "0000000000000000" "2c01" "01" "000000" "0000" "00000000" "00"),
	      "élément HT de la station");
	CHECK(hexeq(ie + 28, 14, "bf0cb0718003faff0000faff0020"), "élément VHT de la station");
	CHECK(hexeq(ie + 42, 9, "dd070050f202000100"), "élément WMM de la station");
	link_choose(&b, LM_VHT, LW_20, all, &lc);
	n = ht_assoc_ies(ie, &b, &lc);
	CHECK(le16(ie + 2) == 0x11ad && le16(ie + 15) == 144, "20 MHz : ni 20/40 ni SGI 40 annoncés");
	u8 sta[6], f[512];
	unhex("021122334455", sta);
	link_choose(&b, LM_VHT, LW_80, all, &lc);
	n = ht_assoc_ies(ie, &b, &lc);
	u32 fl = build_assoc_req_ex(f, &b, sta, 3, 0, 0, ie, n);
	CHECK(fl == 24 + 4 + 6 + 10 + 51 && f[44] == 45 && f[72] == 191 && f[86] == 221, "demande d'association ac (%u)", fl);

	/* TLC v4 */
	u8 c[TLC_CFG_LEN];
	build_tlc_cmd(c, &lc, 0, 3, LW_20);
	CHECK(c[4] == 0 && c[5] == 2 && c[6] == 3 && c[7] == 7 && le16(c + 8) == 3 && le16(c + 10) == 0xff0 &&
		      le16(c + 12) == 0x3ff && le16(c + 18) == 0x3ff && le16(c + 24) == 11454 && lc.max_mpdu == 11454,
	      "TLC : VHT, 20 MHz avant l'autorisation, A+B, SGI, STBC+LDPC, MCS 0-9 x2, MPDU de 11454 (A-MSDU)");
	build_tlc_cmd(c, &lc, 0, 3, LW_80);
	CHECK(c[4] == 2, "TLC : 80 MHz une fois autorisé");
	build_tlc_cmd(c, &lc, 0, 2, LW_80);
	CHECK(le16(c + 8) == 2 && c[6] == 2, "TLC : une chaîne, pas de STBC");

	/* débits */
	CHECK(rate_mbps10(9 | 1u << 4 | 3u << 8 | 2u << 11 | 1u << 20) == 8666, "VHT MCS 9 2x2 80 MHz SGI : 866,6");
	CHECK(rate_mbps10(7 | 2u << 8) == 650, "HT MCS 7 20 MHz : 65");
	CHECK(rate_mbps10(7 | 1u << 8) == 540, "OFDM 54");
	CHECK(rate_mbps10(5 | 1u << 4 | 3u << 8 | 2u << 11) == 4680, "VHT MCS 5 2x2 80 MHz : 468");
	char d[80];
	rate_name(9 | 1u << 4 | 3u << 8 | 2u << 11 | 1u << 20, d, sizeof d);
	CHECK(!strcmp(d, "866.6 Mb/s (VHT MCS 9, 2x2, 80 MHz, SGI)"), "nom du débit : %s", d);

	/* HE (802.11ax) : la même balise avec HE Capabilities, HE Operation et MU EDCA */
	{
		u8 hb[300];
		memcpy(hb, body, o);
		u32 ho = o;
		static const char *he_ies[3] = {
			/* HE cap : MAC (HTC, adaptation, BSR, BA 32 bits, OMI, exposant +3, BQR), PHY (40/80, LDPC, STBC,
			 * DCM, PPE, remplissage 16 µs), MCS reçus 0-11 / 0-9, émis, PPE (2 flux, RU 242 et 484) */
			"23" "0180291a0400" "04200810000080000080" "00" "f6ff" "faff" "998e7a0c",
			"24" "4206002a" "fcff",                         /* HE op : PE 2, RTS 100, couleur 42 */
			"26" "00" "03a408" "27a408" "424308" "623208", /* MU EDCA : BE, BK, VI, VO */
		};
		for (int i = 0; i < 3; i++) {
			u32 l = (u32)strlen(he_ies[i]) / 2;
			hb[ho] = 255;
			hb[ho + 1] = (u8)l;
			unhex(he_ies[i], hb + ho + 2);
			ho += 2 + l;
		}
		struct bss hbss;
		CHECK(parse_beacon(h, hb, ho, 36, -60, &hbss) == 1 && hbss.he && hbss.he_op && hbss.mu_edca, "balise ax");
		CHECK(hbss.he_mac[2] == 0x29 && hbss.he_phy[6] == 0x80 && hbss.he_rx_mcs80 == 0xfff6 && hbss.he_ppe_len == 4 &&
			      hbss.he_ppe[0] == 0x99 && hbss.he_op_params == 0x2a000642 && hbss.mu_edca_ac[1][0] == 0x27,
		      "éléments HE lus (MAC, PHY, MCS, PPE, opération, MU EDCA)");
		struct link_conf hl;
		link_choose(&hbss, LM_HE, LW_80, all, &hl);
		CHECK(hl.he && hl.mode == LM_VHT && hl.he_rates[0] == 0xfff && hl.he_rates[1] == 0x3ff && hl.he_stbc &&
			      hl.he_ldpc && hl.he_dcm && hl.agg_size == 10,
		      "lien HE : MCS 0-11 et 0-9, STBC, LDPC, DCM, exposant A-MPDU 7 + 3");
		CHECK(!strcmp(link_name(&hl), "HE 80 MHz") && link_max_mbps(&hl) == 1200, "HE 80 MHz, 1200 Mb/s au plus (%u)",
		      link_max_mbps(&hl));
		u8 hie[128];
		u32 hn = ht_assoc_ies(hie, &hbss, &hl);
		CHECK(hn == 79 && hexeq(hie + 42, 28, "ff1a23" "0178208ac0a3" "043f0e09fd098c1602f001" "faff" "faff" "611cc771") &&
			      hie[70] == 221,
		      "élément HE de la station (avant WMM, %u octets)", hn);
		link_choose(&hbss, LM_HE, LW_20, all, &hl);
		hn = ht_assoc_ies(hie, &hbss, &hl);
		CHECK(hie[42 + 9] == 0, "HE en 20 MHz : pas de largeur 40/80 annoncée");
		link_choose(&hbss, LM_VHT, LW_80, all, &hl);
		CHECK(!hl.he && ht_assoc_ies(hie, &hbss, &hl) == 51, "norme=ac : pas de HE");
		link_choose(&b, LM_HE, LW_80, all, &hl);
		CHECK(!hl.he && hl.mode == LM_VHT, "point d'accès sans HE : VHT");
		link_choose(&hbss, LM_HE, LW_80, all, &hl);
		u8 tc[TLC_CFG_LEN];
		build_tlc_cmd(tc, &hl, 0, 3, LW_80);
		CHECK(tc[5] == 3 && tc[7] == 0 && le16(tc + 8) == 0x0b && le16(tc + 12) == 0xfff && le16(tc + 18) == 0x3ff,
		      "TLC HE : mode 3, pas de SGI, STBC+LDPC+DCM, MCS 0-11 et 0-9");
		u8 hc[HE_STA_CTXT_MAX];
		CHECK(build_he_sta_cmd(hc, &hbss, 0, 2) == 88 && build_he_sta_cmd(hc, &hbss, 0, 1) == 80 &&
			      build_he_sta_cmd(hc, &hbss, 0, 4) == 0,
		      "STA_HE_CTXT : 88 octets (v2), 80 (v1), v4 inconnue");
		build_he_sta_cmd(hc, &hbss, 0, 2);
		CHECK(hc[0] == 0 && hc[1] == 8 && le32(hc + 4) == 0x3180 && le32(hc + 16) == 0x71,
		      "STA_HE_CTXT : drapeaux %x (PPE, BA 32 bits, MU EDCA, pas ACK_EN), HTC %x", le32(hc + 4), le32(hc + 16));
		CHECK(hexeq(hc + 24, 16, "0305020407070707" "0107000607070707"), "STA_HE_CTXT : seuils PPE (bas, haut)");
		CHECK(hc[40] == 42 && hc[41] == 2 && le16(hc + 42) == 100, "STA_HE_CTXT : couleur 42, PE 2, RTS 100");
		CHECK(le16(hc + 48) == 4 && le16(hc + 50) == 10 && le16(hc + 52) == 7 && le16(hc + 54) == 8 &&
			      le16(hc + 56 + 4) == 3 && le16(hc + 72 + 4) == 2,
		      "STA_HE_CTXT : MU EDCA par AC de la puce (BK, BE, VI, VO)");
		build_he_sta_cmd(hc, &hbss, 0, 3);
		CHECK(hc[44] == 42 && le16(hc + 52) == 4 && hc[24 + 10] == 1, "STA_HE_CTXT v3 : seuils sur 5 largeurs, décalés");
		struct bss nb = hbss;
		nb.he_phy[6] = 0;
		nb.he_phy[9] = 0x40; /* remplissage nominal 8 µs */
		build_he_sta_cmd(hc, &nb, 0, 2);
		CHECK(hc[24] == 0 && hc[25] == 7 && hc[38] == 0 && hc[39] == 7, "sans seuils PPE : remplissage nominal (8 µs)");
		rate_name(11 | 1u << 4 | 4u << 8 | 2u << 11 | 1u << 20, d, sizeof d);
		CHECK(!strcmp(d, "1200.9 Mb/s (HE MCS 11, 2x2, 80 MHz, GI 0,8)"), "débit HE : %s", d);
		CHECK(rate_mbps10(0 | 4u << 8 | 3u << 20) == 73, "HE MCS 0 20 MHz GI 3,2 : 7,3 (%u)", rate_mbps10(0 | 4u << 8 | 3u << 20));
	}

	/* block ack */
	u8 req[9];
	unhex("030005031000004006", req);
	struct addba a;
	u16 dt = 0;
	CHECK(parse_ba_action(req, 9, &a, &dt) == BA_ADDBA_REQ && a.dialog == 5 && a.amsdu == 1 && a.policy == 1 && a.tid == 0 &&
		      a.buf_size == 64 && a.timeout == 0 && a.ssn == 100,
	      "ADDBA : dialogue 5, TID 0, fenêtre 64, SSN %u", a.ssn);
	unhex("030005061400004006", req); /* TID 1, fenêtre 80 (0x50) */
	CHECK(parse_ba_action(req, 9, &a, &dt) == BA_ADDBA_REQ && a.tid == 1 && a.buf_size == 80 && !a.amsdu, "ADDBA TID 1");
	u8 bss_id[6];
	unhex("aabbccddeeff", bss_id);
	n = build_addba_resp(f, bss_id, sta, 9, &a, 64, 0);
	CHECK(n == 33 && le16(f) == 0x00d0 && hexeq(f + 24, 9, "030105000006100000"), "réponse ADDBA (fenêtre 64, sans A-MSDU)");
	u8 del[6];
	unhex("030200582500", del);
	CHECK(parse_ba_action(del, 6, &a, &dt) == BA_DELBA && dt == (5 | 0x100), "DELBA de l'initiateur, TID 5");
	n = build_delba(f, bss_id, sta, 10, 3, 37);
	CHECK(n == 30 && hexeq(f + 24, 6, "030200302500"), "DELBA de la station (TID 3)");
	u8 cat[3] = {4, 0, 0};
	CHECK(parse_ba_action(cat, 3, &a, &dt) == -1, "autre catégorie ignorée");

	/* QoS data */
	u8 eth[64];
	unhex("ffffffffffff0211223344550800", eth);
	for (int i = 14; i < 64; i++)
		eth[i] = (u8)i;
	n = eth_to_80211_qos(f, eth, 64, bss_id, sta, 7, 1, 0);
	CHECK(n == 84 && le16(f) == 0x4188 && le16(f + 24) == 0 && !memcmp(f + 26, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8) &&
		      f[34] == 14,
	      "Ethernet vers QoS data (en-tête 26)");

	/* QoS data reçue : descripteur avec bourrage (2 o après l'en-tête de 26), comme la puce la donne */
	{
		static u8 pk[RX_DESC_V1 + 200];
		memset(pk, 0, sizeof pk);
		u8 *fr = pk + RX_DESC_V1;
		put16(fr, 0x0288); /* QoS data, FromDS */
		memcpy(fr + 4, sta, 6);
		memcpy(fr + 10, bss_id, 6);
		memcpy(fr + 16, bss_id, 6);
		put16(fr + 24, 0);
		/* 2 octets de bourrage en 26-27, puis LLC/SNAP, EAPOL (88 8e), 10 octets */
		memcpy(fr + 28, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8);
		for (int i = 0; i < 10; i++)
			fr[36 + i] = (u8)(0xa0 + i);
		put16(pk, 46);  /* longueur MPDU avec le bourrage */
		pk[3] = 0x20;   /* MFLG2_PAD */
		put32(pk + 12, RX_CRC_OK | RX_OVERRUN_OK);
		struct rx_frame rf;
		u8 out[1600];
		CHECK(parse_rx_mpdu(pk, RX_DESC_V1 + 46, &rf) == 0 && rf.pad && rf.hdrlen == 26 && rf.len == 44, "QoS reçue : bourrage");
		n = rx_to_eth(out, &rf, 0);
		CHECK(n == 14 + 10 && out[12] == 0x88 && out[13] == 0x8e && out[14] == 0xa0 && out[23] == 0xa9,
		      "QoS reçue vers Ethernet : rien de perdu à la fin (%u octets)", n);
	}

	/* réordonnancement */
	struct ro_buf r;
	u8 e[1];
	ro_init();
	ro_start(&r, 0, 5, 10, 8);
	ro_nseen = 0;
	e[0] = 10;
	CHECK(ro_rx(&r, rdata(10, 11, 0), 0, 0, 0, e, 1, ro_collect) == 0 && r.head == 11, "dans l'ordre : remise tout de suite");
	e[0] = 12;
	CHECK(ro_rx(&r, rdata(12, 11, 0), 0, 0, 0, e, 1, ro_collect) == 1 && r.stored == 1, "trou (11) : 12 retenue");
	e[0] = 13;
	CHECK(ro_rx(&r, rdata(13, 11, 0), 0, 0, 0, e, 1, ro_collect) == 1 && r.stored == 2, "13 retenue");
	e[0] = 11;
	CHECK(ro_rx(&r, rdata(11, 14, 0), 0, 0, 0, e, 1, ro_collect) == 1 && r.stored == 0 && r.head == 14, "11 arrive : NSSN 14");
	CHECK(ro_nseen == 3 && ro_seen[0] == 11 && ro_seen[1] == 12 && ro_seen[2] == 13, "remises dans l'ordre 11, 12, 13");
	e[0] = 9;
	CHECK(ro_rx(&r, rdata(9, 14, 1), 0, 0, 0, e, 1, ro_collect) == 1 && r.n_old == 1 && ro_nseen == 3, "ancienne : jetée");
	e[0] = 16;
	CHECK(ro_rx(&r, rdata(16, 14, 0), 0, 0, 0, e, 1, ro_collect) == 1 && r.stored == 1, "16 retenue (14, 15 manquent)");
	ro_release(&r, 17, ro_collect);
	CHECK(ro_nseen == 4 && ro_seen[3] == 16 && r.head == 17 && !r.stored, "FRAME_RELEASE jusqu'à 17 : 16 remise");
	e[0] = 17;
	CHECK(ro_rx(&r, rdata(17, 17, 0), 1, 0, 0, e, 1, ro_collect) == 1 && r.n_drop == 1, "doublon vu par la puce : jeté");
	/* A-MSDU : le NSSN d'une sous-trame qui n'est pas la dernière n'avance pas la tête */
	e[0] = 18;
	CHECK(ro_rx(&r, rdata(18, 17, 0), 0, 0, 0, e, 1, ro_collect) == 1, "18 retenue (17 manque)");
	e[0] = 0x71;
	CHECK(ro_rx(&r, rdata(17, 19, 0), 0, 1, 0, e, 1, ro_collect) == 1 && r.stored == 2 && ro_nseen == 4,
	      "A-MSDU : première sous-trame retenue, rien de libéré");
	e[0] = 0x72;
	CHECK(ro_rx(&r, rdata(17, 19, 0), 0, 1, 1, e, 1, ro_collect) == 1 && !r.stored && ro_nseen == 7 && ro_seen[4] == 0x71 &&
		      ro_seen[5] == 0x72 && ro_seen[6] == 18,
	      "A-MSDU : dernière sous-trame, 17 (deux sous-trames) puis 18");
	/* hors de la fenêtre (8) : la tête avance */
	e[0] = 21;
	ro_rx(&r, rdata(21, 19, 0), 0, 0, 0, e, 1, ro_collect);
	e[0] = 40;
	ro_rx(&r, rdata(40, 19, 0), 0, 0, 0, e, 1, ro_collect);
	CHECK(ro_nseen == 8 && ro_seen[7] == 21 && r.stored == 1, "trame hors de la fenêtre : la fenêtre avance (21 remise)");
	ro_stop(&r, ro_collect);
	CHECK(ro_nseen == 9 && ro_seen[8] == 40 && !r.on, "fin de session : 40 remise");
	/* passage de 4095 à 0 */
	ro_start(&r, 0, 5, 4094, 64);
	ro_nseen = 0;
	e[0] = 1;
	ro_rx(&r, rdata(0, 4094, 0), 0, 0, 0, e, 1, ro_collect);
	e[0] = 2;
	ro_rx(&r, rdata(4095, 4094, 0), 0, 0, 0, e, 1, ro_collect);
	e[0] = 3;
	ro_rx(&r, rdata(4094, 1, 0), 0, 0, 0, e, 1, ro_collect);
	CHECK(ro_nseen == 3 && ro_seen[0] == 3 && ro_seen[1] == 2 && ro_seen[2] == 1 && r.head == 1, "4094, 4095, 0 dans l'ordre");
	/* réserve pleine (RO_POOL / 63 sessions de 63 trames retenues, puis une dernière qui prend le reste) : la
	 * trame de trop remet tout ce que sa session retenait */
	enum { RO_NS = RO_POOL / 63, RO_REST = RO_POOL - RO_NS * 63 };
	static struct ro_buf rs[RO_NS + 1];
	ro_init();
	ro_nseen = 0;
	int ok = 1;
	for (int k = 0; k < RO_NS; k++) {
		ro_start(&rs[k], (u8)(k & 7), (u8)k, 0, 64);
		for (u16 sn = 1; sn < 64; sn++)
			ok &= ro_rx(&rs[k], rdata(sn, 0, 0), 0, 0, 0, e, 1, ro_collect) == 1;
	}
	ro_start(&rs[RO_NS], 0, RO_NS, 0, 64);
	for (u16 sn = 1; sn <= RO_REST; sn++)
		ok &= ro_rx(&rs[RO_NS], rdata(sn, 0, 0), 0, 0, 0, e, 1, ro_collect) == 1;
	CHECK(ok && rs[RO_NS].stored == RO_REST, "%d trames retenues", RO_POOL);
	CHECK(ro_rx(&rs[RO_NS], rdata(RO_REST + 1, 0, 0), 0, 0, 0, e, 1, ro_collect) == 0 && rs[RO_NS].stored == 0 &&
		      ro_nseen == RO_REST && rs[RO_NS].n_full == 1,
	      "réserve pleine : la session remet ses %d trames, puis la nouvelle", RO_REST);
	for (int k = 0; k <= RO_NS; k++)
		ro_stop(&rs[k], ro_collect);
	CHECK(ro_nseen == RO_REST + RO_NS * 63, "fin des sessions : tout est remis (%d)", ro_nseen);

	/* émission agrégée : notification de block ack compressée (COMPRESSED_BA_RES), places rendues */
	u8 ba[48];
	memset(ba, 0, sizeof ba);
	put32(ba, 0);
	ba[4] = 0;
	put16(ba + 14, 21);
	put16(ba + 16, 20);
	put16(ba + 28, 2);
	put16(ba + 32, 9);
	put16(ba + 34, 200);
	ba[37] = 0;
	put16(ba + 40, 8);
	put16(ba + 42, 7);
	ba[45] = 15;
	struct ba_notif bn;
	CHECK(parse_ba_notif(ba, 48, &bn) == 0 && bn.txed == 21 && bn.done == 20 && bn.n == 2 && bn.q[0].qid == 9 &&
		      bn.q[0].idx == 200 && bn.q[0].tid == 0 && bn.q[1].qid == 8 && bn.q[1].idx == 7 && bn.q[1].tid == 15,
	      "notification de block ack : 2 files, 21 trames, 20 accusées");
	CHECK(parse_ba_notif(ba, 47, &bn) == -1 && parse_ba_notif(ba, 20, &bn) == -1, "notification de block ack courte : refusée");
	CHECK(txq_reclaim(180, 220, 200, 256, 256) == 200, "block ack : places rendues jusqu'à 200");
	CHECK(txq_reclaim(200, 220, 190, 256, 256) == 200, "réponse en retard (190) : rien ne recule");
	CHECK(txq_reclaim(200, 220, 230, 256, 256) == 200, "indice au-delà de l'écriture : ignoré");
	CHECK(txq_reclaim(250, 10, 4, 256, 256) == 4, "passage de 255 à 0");
	CHECK(txq_reclaim(60, 70, 66, 64, 256) == 66 && txq_reclaim(60, 70, 2, 64, 256) == 66,
	      "file de 64 : indice modulo 64 (2 = 66)");
	/* A-MSDU : en-tête, sous-trames bourrées à 4 octets, limite du corps */
	static u8 am[4200];
	u8 e1[14 + 101], e2[14 + 60];
	memset(e1, 0x11, sizeof e1);
	memset(e2, 0x22, sizeof e2);
	for (int i = 0; i < 6; i++) {
		e1[i] = (u8)(0xd0 + i);
		e1[6 + i] = (u8)(0x50 + i);
	}
	e1[12] = 0x08, e1[13] = 0x00;
	e2[12] = 0x08, e2[13] = 0x06;
	const u8 ap[6] = {2, 0, 0, 0, 0, 1}, me[6] = {2, 0, 0, 0, 0, 2};
	u32 an = amsdu_hdr(am, ap, me, 1, 0);
	CHECK(an == 26 && le16(am) == 0x4188 && !memcmp(am + 4, ap, 6) && !memcmp(am + 10, me, 6) && !memcmp(am + 16, ap, 6) &&
		      le16(am + 24) == 0x80,
	      "A-MSDU : QoS data vers le DS, protégée, adresse 3 = BSSID, bit A-MSDU");
	an = amsdu_add(am, an, e1, sizeof e1, 4000);
	CHECK(an == 26 + 14 + 8 + 101 && am[26] == 0xd0 && am[32] == 0x50 && am[38] == 0 && am[39] == 109 && am[40] == 0xaa &&
		      am[46] == 0x08 && am[47] == 0x00 && am[48] == 0x11,
	      "A-MSDU : première sous-trame (DA, SA, longueur 109 gros boutiste, LLC/SNAP, IPv4)");
	u32 an2 = amsdu_add(am, an, e2, sizeof e2, 4000);
	CHECK(an2 == 26 + 124 + 14 + 8 + 60 && an == 149 && am[an] == 0 && am[an + 1] == 0x22 && am[26 + 124] == 0x22 && am[26 + 124 + 13] == 68 &&
		      am[26 + 124 + 21] == 0x06,
	      "A-MSDU : deuxième sous-trame après un octet de bourrage (123 -> 124)");
	CHECK(amsdu_add(am, an2, e1, sizeof e1, 300) == 0 && amsdu_add(am, an2, e1, 13, 4000) == 0,
	      "A-MSDU : corps trop long ou trame trop courte : refusée");
	u32 big = amsdu_hdr(am, ap, me, 1, 0), k = 0;
	static u8 e3[1514];
	memset(e3, 0x33, sizeof e3);
	while ((an = amsdu_add(am, big, e3, sizeof e3, 3895 - 50)) != 0)
		big = an, k++;
	CHECK(k == 2 && big == 26 + 1522 + 2 + 1522, "A-MSDU de 3845 octets au plus : deux trames de 1514 (%u)", k);
}
