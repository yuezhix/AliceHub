/*
 * Generic CG / replay gallery unlock.
 * Included by modifier.c inside #ifndef MODIFIER_OFFLINE_ONLY.
 *
 * Instead of writing save files, this calls the game's own "unlock all"
 * methods (the same code its debug menus use) and then its own save routine,
 * so the global save stays in the format the game expects.
 *
 * Detection is by name and signature in the loaded .ain, not by game id, so
 * every game built on the same framework is covered.
 */

#ifndef SYSTEM4_MODIFIER_CGUNLOCK_INC
#define SYSTEM4_MODIFIER_CGUNLOCK_INC

#define CGU_MAX_CALLS 6

struct cgu_framework {
	const char *name;          /* log label */
	const char *struct_name;   /* owner struct of the methods */
	const char *unlock[CGU_MAX_CALLS]; /* method names after '@', called in order */
	const char *save[4];       /* first one found is called afterwards */
};

static const struct cgu_framework cgu_frameworks[] = {
	/* SACT-era titles: こすぷれれもん, D.P.S. Ver.N, 神武, Rance6 after story. */
	{ "GlobalDataManager", "tagGlobalDataManager",
	  { "setAllCgFlag", "setAllKaisoFlag", "setAllStoryFlag", "setAllMusicFlag", "setAllBgmFlag", NULL },
	  { "saveData", "save", "Save", NULL } },
};

struct cgu_plan {
	const struct ain *for_ain;
	const struct cgu_framework *fw;
	int global;                /* global holding the owner struct, -1 if none */
	int unlock_fno[CGU_MAX_CALLS];
	int save_fno;
};

static struct cgu_plan s_cgu = { NULL, NULL, -1, { -1, -1, -1, -1, -1, -1 }, -1 };

/* A method we can call blindly: no args, or one int/bool argument (we pass 1). */
static bool cgu_callable(int fno)
{
	if (fno < 0 || fno >= ain->nr_functions)
		return false;
	const struct ain_function *f = &ain->functions[fno];
	if (f->nr_args == 0)
		return true;
	return f->nr_args == 1 && (f->vars[0].type.data == AIN_INT || f->vars[0].type.data == AIN_BOOL);
}

static int cgu_method(const char *struct_name, const char *method)
{
	char name[256];
	snprintf(name, sizeof(name), "%s@%s", struct_name, method);
	int fno = ain_get_function(ain, name);
	return cgu_callable(fno) ? fno : -1;
}

static int cgu_find_global(int struct_idx)
{
	for (int i = 0; i < ain->nr_globals; i++) {
		const struct ain_type *t = &ain->globals[i].type;
		if ((t->data == AIN_STRUCT || t->data == AIN_REF_STRUCT) && t->struc == struct_idx)
			return i;
	}
	return -1;
}

static const struct cgu_plan *cgu_plan(void)
{
	if (!ain)
		return NULL;
	if (s_cgu.for_ain == ain)
		return s_cgu.fw ? &s_cgu : NULL;
	s_cgu = (struct cgu_plan){ ain, NULL, -1, { -1, -1, -1, -1, -1, -1 }, -1 };
	for (size_t k = 0; k < sizeof(cgu_frameworks) / sizeof(cgu_frameworks[0]); k++) {
		const struct cgu_framework *fw = &cgu_frameworks[k];
		int st = ain_get_struct(ain, (char *)fw->struct_name);
		if (st < 0)
			continue;
		int global = cgu_find_global(st);
		if (global < 0)
			continue;
		bool any = false;
		int fnos[CGU_MAX_CALLS];
		for (int i = 0; i < CGU_MAX_CALLS; i++) {
			fnos[i] = fw->unlock[i] ? cgu_method(fw->struct_name, fw->unlock[i]) : -1;
			any |= fnos[i] >= 0;
		}
		if (!any)
			continue;
		int save = -1;
		for (int i = 0; i < 4 && fw->save[i] && save < 0; i++)
			save = cgu_method(fw->struct_name, fw->save[i]);
		s_cgu.fw = fw;
		s_cgu.global = global;
		memcpy(s_cgu.unlock_fno, fnos, sizeof(fnos));
		s_cgu.save_fno = save;
		NOTICE("CG unlock: %s framework (global %d, save %s)", fw->name, global,
		       save >= 0 ? ain->functions[save].name : "none");
		return &s_cgu;
	}
	return NULL;
}

static bool cgu_call(int fno, int slot)
{
	if (fno < 0 || vm_callstack_has_fno(fno))
		return false;
	int32_t saved_sp = stack_ptr;
	bool saved_dg = dg_callbegin_pending;
	dg_callbegin_pending = false;
	if (ain->functions[fno].nr_args == 1)
		stack_push(1);
	vm_call(fno, slot);
	vm_mod_discard_return(fno, saved_sp);
	dg_callbegin_pending = saved_dg;
	return true;
}

static bool cgu_unlock_all(void)
{
	const struct cgu_plan *p = cgu_plan();
	if (!p || !vm_globals_ready())
		return false;
	int slot = global_get(p->global).i;
	if (!vm_safe_get_page(slot)) {
		WARNING("CG unlock: %s object is not created yet", p->fw->name);
		return false;
	}
	int called = 0;
	for (int i = 0; i < CGU_MAX_CALLS; i++) {
		if (cgu_call(p->unlock_fno[i], slot)) {
			NOTICE("CG unlock: called %s", ain->functions[p->unlock_fno[i]].name);
			called++;
		}
	}
	if (called && cgu_call(p->save_fno, slot))
		NOTICE("CG unlock: saved with %s", ain->functions[p->save_fno].name);
	return called > 0;
}

/*
 * EV_MEMORY titles (まなな series, 魔女の贖罪, ...): a global EvSaveData holds
 * anV_Flag[] (one per gallery cell) and anEV_Flag[] (events, read by the
 * replay menu through GetRecollectionFlag). The game writes them to its
 * "...SYS.asd" through a no-argument routine.
 */
struct cgu_evm {
	const struct ain *for_ain;
	int global;
	int save_fno;
};

static struct cgu_evm s_evm = { NULL, -1, -1 };

static const struct cgu_evm *cgu_evm(void)
{
	if (!ain)
		return NULL;
	if (s_evm.for_ain == ain)
		return s_evm.global >= 0 ? &s_evm : NULL;
	s_evm = (struct cgu_evm){ ain, -1, -1 };
	int st = ain_get_struct(ain, "EvSaveData");
	if (st < 0 || ain_get_function(ain, "EvSaveData@SetCgFlag") < 0)
		return NULL;
	int global = cgu_find_global(st);
	if (global < 0)
		return NULL;
	static const char *const savers[] = { "SaveSystemData", "SaveFlag", "SaveSysData", "SaveSystem" };
	int save = -1;
	for (size_t i = 0; i < sizeof(savers) / sizeof(*savers) && save < 0; i++) {
		int fno = ain_get_function(ain, (char *)savers[i]);
		if (fno >= 0 && ain->functions[fno].nr_args == 0)
			save = fno;
	}
	if (save < 0)
		return NULL;
	s_evm.global = global;
	s_evm.save_fno = save;
	NOTICE("CG unlock: EV_MEMORY framework (global %d, save %s)", global, ain->functions[save].name);
	return &s_evm;
}

static int cgu_fill_ints(struct page *owner, const char *member)
{
	struct page *arr = vm_get_field_page(owner, member, NULL);
	if (!arr || arr->type != ARRAY_PAGE || arr->array.rank != 1)
		return 0;
	for (int i = 0; i < arr->nr_vars; i++)
		arr->values[i].i = 1;
	return arr->nr_vars;
}

static bool cgu_evm_unlock(const struct cgu_evm *e)
{
	struct page *esd = vm_safe_get_page(global_get(e->global).i);
	if (!esd || esd->type != STRUCT_PAGE) {
		WARNING("CG unlock: EvSaveData is not created yet");
		return false;
	}
	int cg = cgu_fill_ints(esd, "anV_Flag");
	int ev = cgu_fill_ints(esd, "anEV_Flag");
	NOTICE("CG unlock: set %d CG and %d event flags", cg, ev);
	if (!cg && !ev)
		return false;
	return cgu_call(e->save_fno, -1);
}

static bool cgu_available(void)
{
	return cgu_plan() != NULL || cgu_evm() != NULL;
}

/* Handles {"unlockAllCg":true} for any game; false if the action is something else. */
static bool cgu_try_action(const char *json_str)
{
	if (!json_str || !strstr(json_str, "\"unlockAllCg\""))
		return false;
	cJSON *act = cJSON_Parse(json_str);
	if (!act)
		return false;
	cJSON *it = cJSON_GetObjectItem(act, "unlockAllCg");
	bool mine = cJSON_IsTrue(it) && cJSON_GetArraySize(act) == 1;
	if (mine) {
		const struct cgu_evm *e = cgu_evm();
		if (cgu_plan())
			cgu_unlock_all();
		else if (e)
			cgu_evm_unlock(e);
	}
	cJSON_Delete(act);
	return mine;
}

#endif /* SYSTEM4_MODIFIER_CGUNLOCK_INC */
