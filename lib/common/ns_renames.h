/**
 * @file
 * @brief Renaming of symbols from cgraph.h and types.h for use in Network
 * Simplex (ns.c).
 * @ingroup network_simplex
 *
 * This file #define's all cgraph and types names used in `ns.c` as `ns_FOO` so
 * we can transition to a simplified graph data structure with minimal changes
 * to `ns.c` for easier review.
 *
 * It also renames `rank2` and `rank` so that wrappers can intercept calls to
 * them in `ns_intfc.c`.
 *
 * TODO: Rename the `ns` graph methods and do a string replace on ns.c in a
 * separate change.
 */

#define Agnode_t ns_Agnode_t

#define Agedge_t ns_Agedge_t

#undef AGDATA
#define AGDATA(obj) ns_AGDATA(obj)

#define agfstnode ns_agfstnode

#define agnxtnode ns_agnxtnode

#define agnameof ns_agnameof

#undef agtail
#define agtail(e) ns_agtail(e)
#undef aghead
#define aghead(e) ns_aghead(e)

#define graph_t ns_graph_t
#define node_t ns_node_t
#define edge_t ns_edge_t

// types.h:39
#define elist ns_elist

#undef free_list
#define free_list(L) ns_free_list(L)

#undef GD_nlist
#define GD_nlist(g) ns_GD_nlist(g)

#undef ND_in
#define ND_in(n) ns_ND_in(n)

#undef ND_lim
#define ND_lim(n) ns_ND_lim(n)

#undef ND_low
#define ND_low(n) ns_ND_low(n)

#undef ND_mark
#define ND_mark(n) ns_ND_mark(n)

#undef ND_next
#define ND_next(n) ns_ND_next(n)

#undef ND_node_type
#define ND_node_type(n) ns_ND_node_type(n)

#undef ND_onstack
#define ND_onstack(n) ns_ND_onstack(n)

#undef ND_order
#define ND_order(n) ns_ND_order(n)

#undef ND_out
#define ND_out(n) ns_ND_out(n)

#undef ND_par
#define ND_par(n) ns_ND_par(n)

#undef ND_priority
#define ND_priority(n) ns_ND_priority(n)

#undef ND_rank
#define ND_rank(n) ns_ND_rank(n)

#undef ND_tree_in
#define ND_tree_in(n) ns_ND_tree_in(n)

#undef ND_tree_out
#define ND_tree_out(n) ns_ND_tree_out(n)

#undef ED_cutvalue
#define ED_cutvalue(e) ns_ED_cutvalue(e)

#undef ED_minlen
#define ED_minlen(e) ns_ED_minlen(e)

#undef ED_tree_index
#define ED_tree_index(e) ns_ED_tree_index(e)

#undef ED_weight
#define ED_weight(e) ns_ED_weight(e)

// ns_intfc.c
#define rank2 ns_rank2
#define rank ns_rank
