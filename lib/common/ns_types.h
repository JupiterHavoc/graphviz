/**
 * @file
 * @brief Specizlied graph, node and edge info for use in ns.c.
 * @ingroup network_simplex
 *
 * Declarations from types.h (and rank and rank2 from render.h) simplified and
 * renamed "ns_*" for use in ns.c after renaming.
 */

/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/

#pragma once

#include <stddef.h>

// types.h:39
typedef struct ns_Agraph_s ns_graph_t;
typedef struct ns_Agnode_s ns_node_t;
typedef struct ns_Agedge_s ns_edge_t;

typedef struct ns_elist {
  ns_edge_t **list;
  size_t size;
  size_t allocated;
} ns_elist;

#define ns_elist_append(item, L)                                               \
  do {                                                                         \
    L.list = gv_recalloc(L.list, L.size + 1, L.size + 2, sizeof(edge_t *));    \
    L.allocated = L.size + 2 L.ns_list[L.size++] = item;                       \
    L.ns_list[L.size] = NULL;                                                  \
  } while (0)
#define ns_alloc_elist(n, L)                                                   \
  do {                                                                         \
    L.size = 0;                                                                \
    L.list = gv_calloc(n + 1, sizeof(edge_t *));                               \
    L.allocated = n + 1;                                                       \
  } while (0)
#define free_list(L) free(L.list)
// append a list item which we know will fit.
#define ns_elist_append_in_place(item, L)                                      \
  do {                                                                         \
    assert(L.size < L.allocated);                                              \
    L.list[L.size++] = item;                                                   \
    L.list[L.size] = NULL;                                                     \
  } while (0)

#define ns_free_list(L) free(L.list)

/// Simpligied @ref Agraphinfo_t inlined into @ref Agraph_s for use in NSlimit
struct ns_Agraph_s {
  size_t num_nodes;
  size_t num_edges;
  ns_node_t *ns_nlist; // all allocated nodes as an array of size num_nodes.
  ns_edge_t *ns_edges; // all allocated edges as an array of size num_edges.
  char *tbbalance;     // original graph attribute "TBbalance"
  char *name;          // original graph name
};

#define ns_GD_nlist(g) ((g)->ns_nlist)

/// Simplified @ref Agnodeinfo_t inlined into Agnode_s for use in NS.
///
/// All fields correspond to Agnodeinfo_t and Agnode_s fields,
/// but are renamed "ns_" to reduce risk of errors during transition.
struct ns_Agnode_s {
  char ns_node_type;
  size_t ns_mark;
  char ns_onstack;
  ns_node_t *ns_next;
  ns_elist ns_in;
  ns_elist ns_out;
  int ns_rank;
  int ns_order; /* initially, order = 1 for ordered edges */
  ns_elist ns_tree_in;
  ns_elist ns_tree_out;
  ns_edge_t *ns_par;
  int ns_low;
  int ns_lim;
  int ns_priority;
  char *name; // TODO: should really be const, but that has far-reaching
              // implications.
};

/// Accessors for NS node fields
///
/// Each corresponds to an ND_*() macro but is renamed
/// to avoid errors
#define ns_ND_in(n) ((n)->ns_in)
#define ns_ND_lim(n) ((n)->ns_lim)
#define ns_ND_low(n) ((n)->ns_low)
#define ns_ND_mark(n) ((n)->ns_mark)
#define ns_ND_next(n) ((n)->ns_next)
#define ns_ND_node_type(n) ((n)->ns_node_type)
#define ns_ND_onstack(n) ((n)->ns_onstack)
#define ns_ND_order(n) ((n)->ns_order)
#define ns_ND_out(n) ((n)->ns_out)
#define ns_ND_par(n) ((n)->ns_par)
#define ns_ND_priority(n) ((n)->ns_priority)
#define ns_ND_rank(n) ((n)->ns_rank)
#define ns_ND_tree_in(n) ((n)->ns_tree_in)
#define ns_ND_tree_out(n) ((n)->ns_tree_out)

/// Simplified @ref Agedgeinfo_t inlined into @ref Agedge_s for use in NS
///
/// All fields correspond to Agedgeinfo_t and Agedge_s fields,
/// but are renamed "ns_" to reduce risk of errors during transition.
struct ns_Agedge_s {
  int ns_weight;
  int ns_cutvalue;
  int ns_tree_index;
  int ns_minlen;
  ns_node_t *ns_head;
  ns_node_t *ns_tail;
};

#define ns_ED_cutvalue(e) ((e)->ns_cutvalue)
#define ns_ED_minlen(e) ((e)->ns_minlen)
#define ns_ED_tree_index(e) ((e)->ns_tree_index)
#define ns_ED_weight(e) ((e)->ns_weight)

// render.h:49
#ifndef RENDER_API
#define NO_RENDER_API
#ifdef GVDLL
#ifdef GVC_EXPORTS
#define RENDER_API __declspec(dllexport)
#else
#define RENDER_API __declspec(dllimport)
#endif
#endif

#ifndef RENDER_API
#define RENDER_API /* nothing */
#endif
#endif // RENDER_API

RENDER_API int ns_rank(ns_graph_t *g, int balance, int maxiter);
RENDER_API int ns_rank2(ns_graph_t *g, int balance, int maxiter,
                        int search_size);

#ifdef NO_RENDER_API
#undef RENDER_API
#undef NO_RENDER_API
#endif // NO_RENDER_API
