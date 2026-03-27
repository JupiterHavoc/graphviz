/**
 * @file
 * @brief Wrapper to translate Graphiz API graph to/from reduced graph when
   calling @ref rank and @ref rank2.
 * @ingroup common_render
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

#include <assert.h>
#include <cgraph/cgraph.h>
#include <common/ns_cgraph.h>
#include <common/ns_types.h>
#include <common/render.h>
#include <common/types.h>
#include <util/exit.h>
#include <util/hashmap_c/hashmap.h>

char *ns_agnameof(ns_Agnode_t *n) { return n->name; }
char *ns_agnameof_graph(ns_Agraph_t *n) { return n->name; }

/// Hashmap-based data structures to store node and edge mappings
/// from GV graph nodes and edges to NS graph nodes and edges.

/// Add a convenience typedef.  All hashmaps use the same type.
typedef struct hashmap hashmap_t;

/// Data structure to map GV edge to corresponding NS edge.
typedef struct edge_to_ns_edge {
  const edge_t *edge;
  ns_edge_t *ns_edge;
} edge_to_ns_edge_t;

static int edge_to_ns_edge_compare(const void *a, const void *b, void *udata) {
  const edge_to_ns_edge_t *ua = a;
  const edge_to_ns_edge_t *ub = b;
  (void)udata;
  return ua->edge != ub->edge;
}

static uint64_t edge_to_ns_edge_hash(const void *item, uint64_t seed0,
                                     uint64_t seed1) {
  const struct edge_to_ns_edge *user = item;
  return hashmap_sip(&(user->edge), sizeof(void *), seed0, seed1);
}

/// Data structure to map GV node to corresponding NS node.
typedef struct node_to_ns_node {
  const node_t *node;
  ns_node_t *ns_node;
} node_to_ns_node_t;

static int node_to_ns_node_compare(const void *a, const void *b, void *udata) {
  const node_to_ns_node_t *ua = a;
  const node_to_ns_node_t *ub = b;
  (void)udata;
  return ua->node != ub->node;
}

static uint64_t node_to_ns_node_hash(const void *item, uint64_t seed0,
                                     uint64_t seed1) {
  const struct node_to_ns_node *user = item;
  return hashmap_sip(&(user->node), sizeof(void *), seed0, seed1);
}

/// Wrapper to call gv_realloc in a way which is compatible with real realloc
/// and is more convenient to use below.
static void *gv_realloc_wrapper(void *ptr, size_t new_size) {
  return gv_realloc(ptr, new_size, new_size);
}

/// gv_strdup doesn't like NULL, so wrap it for convenience.
static char *alloc_string(const char *s) {
  if (s != NULL) {
    return gv_strdup(s);
  }
  return NULL;
}

/// Copy NS input fields from GV node to NS node`n`, ignoring edges
/// and those fields whose values aren't written elsewhere in GV.
///
/// Record the mapping in `node_map`.
static void copy_node(node_t *n, ns_node_t *ns_n, hashmap_t *node_map) {
  // copy over interesting node fields, excluding edges and nodes,
  // which will be processed later.
  *ns_n = (ns_node_t){
      .ns_node_type = ND_node_type(n),
      // TODO: these 2 are written elsewhere in GV, but probably those
      //      values aren't needed here.
      .ns_mark = ND_mark(n),
      .ns_onstack = ND_onstack(n),
      // skip node, edge, and output-only fields:
      // .ns_next =
      // .ns_in =
      // .ns_out =
      // TODO: these 2 are written elsewhere in GV, but probably those
      //      values aren't needed here.
      .ns_rank = ND_rank(n),
      .ns_order = ND_order(n),
      // .ns_tree_in = ,
      // .ns_tree_out =,
      // .ns_par = ,
      // TODO: these 2 are written elsewhere in GV, but probably those
      //      values aren't needed here.
      .ns_low = ND_low(n), // used in mincross
      .ns_lim = ND_lim(n), // used in neatogen/multi/neatosplines.

      // .ns_priority = ND_priority(n)
  };
  // Note that agnameof may return a pointer into a static buffer,
  // so we need to use or copy immediately.
  const char *node_name = agnameof((char *)n);
  ns_n->name = alloc_string(node_name);
  hashmap_set(node_map, &(node_to_ns_node_t){.node = n, .ns_node = ns_n});
}

/// Abstraction to translate GV node to the corresponding NS node,
/// since the hashmap interface is pretty messy.
static ns_node_t *map_node(const node_t *node, const hashmap_t *node_map) {
  if (node == NULL)
    return NULL;
  node_to_ns_node_t *node_record = (node_to_ns_node_t *)hashmap_get(
      node_map, &(const node_to_ns_node_t){.node = node});
  assert(node_record != NULL);
  if (node_record == NULL) {
    fprintf(stderr, "node missing in translation map");
    graphviz_exit(EXIT_FAILURE);
  } else {
    return node_record->ns_node;
  }
}

/// Translate the provided out-edge of type `edge_t` to the corresponding
/// `ns_edge_t`. by looking it up in edge_map.
static ns_edge_t *translate_out_edge(const edge_t *edge,
                                     const hashmap_t *out_edge_map) {
  if (edge == NULL)
    return NULL;

  assert(AGTYPE(edge) == AGOUTEDGE);
  edge_to_ns_edge_t *edge_record = (edge_to_ns_edge_t *)hashmap_get(
      out_edge_map, &(const edge_to_ns_edge_t){.edge = edge});
  assert(edge_record != NULL);
  if (edge_record == NULL) {
    fprintf(stderr, "edge missing in translation map");
    graphviz_exit(EXIT_FAILURE);
  } else {
    return edge_record->ns_edge;
  }
}

/// Translate the provided edge of type `edge_t` to the corresponding
/// `ns_edge_t`. by looking up the corresponding out-edge in edge_map.
static ns_edge_t *translate_edge(const edge_t *edge,
                                 const hashmap_t *out_edge_map) {
  if (edge == NULL)
    return NULL;

  const edge_t *out_edge = AGMKOUT(edge);
  return translate_out_edge(out_edge, out_edge_map);
}

#ifdef DEBUG
/// Double-check that an elist is translated correctly.
static void check_elist(const elist *orig_elist, const ns_elist *new_ns_elist,
                        const hashmap_t *out_edge_map) {
  assert(new_ns_elist->size == orig_elist->size);
  // assert(new_ns_elist->allocated == orig_elist->allocated);
  unsigned num_edges = new_ns_elist->size;
  for (unsigned i = 0; i < num_edges; i++) {
    assert(translate_edge(orig_elist->list[i], out_edge_map) ==
           new_ns_elist->list[i]);
  }
  if (num_edges > 0) {
    assert(new_ns_elist->list[num_edges] == NULL);
    assert(orig_elist->list[num_edges] == NULL);
  }
}
#endif // DEBUG

/// After NS is complete, copy the solution values from the NS node,
/// to the original input nodes.
/// #ifdef DEBUG, also check for consistency of edge lists.
static void copy_out_fields_of_node(const ns_node_t *ns_n, node_t *n,
                                    const hashmap_t *node_map,
                                    const hashmap_t *out_edge_map) {
  // Copy out solution values from NS node.
  // Check others.
  assert(ND_node_type(n) == ns_ND_node_type(ns_n));
  ND_mark(n) = ns_ND_mark(ns_n);
  ND_onstack(n) = ns_ND_onstack(ns_n);
  assert(map_node(ND_next(n), node_map) == ns_ND_next(ns_n));
#ifdef DEBUG
  // Double-check consistency while debugging.
  check_elist(&ND_in(n), &ns_ND_in(ns_n), out_edge_map);
  check_elist(&ND_out(n), &ns_ND_out(ns_n), out_edge_map);
#endif // DEBUG
  (void)out_edge_map;
  ND_rank(n) = ns_ND_rank(ns_n);
  ND_order(n) = ns_ND_order(ns_n);
  ND_low(n) = ns_ND_low(ns_n);
  ND_lim(n) = ns_ND_lim(ns_n);
  // ND_priority(n) = ns_ND_priority(ns_n);
}

/// Copy fields relevant to NS from GV out-edges `e` to corresponding
/// NS edge `e_s`, and store correspondence in `out_edge_map`.
///
/// These include tail node from `e` and head node obtained from its
/// corresponding in-edge, translated using `node_map`.
///
/// AGDATA for out-edge and corresponding in-edge info must be identical.
///
/// @param e_out The GV out-edge, from which fields are read
/// @param ns_e The corresponding NS edge, where fields are stored
/// @param node_map The total map from GV nodes to NS nodes
/// @param out_edge_map The partial incomplete map from GV out-edges
///                     to NS edges to store the new edge correspondence.
static void copy_edge(const edge_t *e_out, ns_edge_t *ns_e,
                      const hashmap_t *node_map, hashmap_t *out_edge_map) {
  assert(AGTYPE(e_out) == AGOUTEDGE);
  Agedgeinfo_t *out_data = (Agedgeinfo_t *)AGDATA(e_out);
  const edge_t *e_in = AGOUT2IN(e_out); // map is keyed by in edges
  assert(AGTYPE(e_in) == AGINEDGE);
  Agedgeinfo_t *in_data = (Agedgeinfo_t *)AGDATA(e_in);
  assert(out_data != NULL);
  if (in_data != out_data) {
    assert(in_data == NULL);
  }
  ns_node_t *ns_head = map_node(AGHEAD(e_out), node_map);
  ns_node_t *ns_tail = map_node(AGTAIL(e_out), node_map);
  *ns_e = (struct ns_Agedge_s){
      .ns_weight = out_data->weight,
      .ns_cutvalue = out_data->cutvalue,
      .ns_tree_index = out_data->tree_index,
      .ns_minlen = out_data->minlen,
      .ns_head = ns_head,
      .ns_tail = ns_tail,
  };
  hashmap_set(out_edge_map,
              &(edge_to_ns_edge_t){.edge = e_out, .ns_edge = ns_e});
}

/// Copy NS solution fields from `ns_edge` `ns_e` to `edge` `e`.
/// If debug build, double-check that some other fields haven't changed.
///
/// @param ns_e the NS edge
/// @param e_out the corresponding GV out-edge
/// @param node_map the total map from GV nodes to NS nodes
/// @param out_edge_map the total from GV out-edges to NS edges
static void copy_out_fields_of_edge(const ns_edge_t *ns_e, edge_t *e_out,
                                    const hashmap_t *node_map,
                                    const hashmap_t *out_edge_map) {
  edge_t *e_in = AGMKIN(e_out);
  assert(e_out == AGMKOUT(e_out));
  Agedgeinfo_t *in_data = (Agedgeinfo_t *)AGDATA(e_in);
  Agedgeinfo_t *out_data = (Agedgeinfo_t *)AGDATA(e_out);
  assert(AGTYPE(e_in) == AGINEDGE);
  assert(AGTYPE(e_out) == AGOUTEDGE);
  assert(out_data != NULL);
  if (in_data != out_data) {
    assert(in_data == NULL);
  }
  assert(translate_edge(e_out, out_edge_map) == ns_e);
  // Use abstractions for head and tail since it's confusing:
  ns_node_t *ns_head = map_node(AGHEAD(e_out), node_map);
  ns_node_t *ns_tail = map_node(AGTAIL(e_out), node_map);
  assert(ns_head == ns_e->ns_head);
  assert(ns_tail == ns_e->ns_tail);
  ED_weight(e_out) = ns_ED_weight(ns_e);
  ED_cutvalue(e_out) = ns_ED_cutvalue(ns_e);
  ED_tree_index(e_out) = ns_ED_tree_index(ns_e);
  ED_minlen(e_out) = ns_ED_minlen(ns_e);
}

/// Count the total number of out edges in the GV graph.
static unsigned count_out_edges(node_t *n) {
  unsigned num_edges = 0;
  edge_t *e;
  for (int i = 0; (e = ND_out(n).list[i]); i++) {
    assert(agtail(e) == n);
    ++num_edges;
  }
  return num_edges;
}

/// Populate the list of NS edge pointers `ns_el` with pointers to the
/// NS edges corresponding to the GV out-edge pointers in `el`.
///
/// @param node GV node for sanity-checking in debug mode
/// @param el the list of GV out-edges
/// @param ns_el [in/out] an empty list of NS edges
/// @param out_edge_map The (populated) map from GV to NS edges
static void copy_elist(const node_t *node, const elist *el, ns_elist *ns_el,
                       const hashmap_t *out_edge_map) {
  unsigned num_edges = el->size;
  assert(ns_el->size == 0);
  ns_alloc_elist(num_edges, (*ns_el));
  for (unsigned i = 0; i < num_edges; i++) {
    edge_t *edge = el->list[i];
    // in_node is at tail, out_node is at head
    assert(AGHEAD(edge) == node);
    edge_t *in_edge = AGMKIN(edge);
    edge_t *out_edge = AGMKOUT(edge);
    assert(in_edge != out_edge);
    assert(AGHEAD(edge) == node);
    assert(out_edge->node == node);
    ns_elist_append_in_place(translate_edge(el->list[i], out_edge_map),
                             (*ns_el));
  }
}

/// Translate node fields referring to edges and other nodes from GV to NS.
/// These were not copied in `copy_node` above.
///
/// @aparam node the GV node
/// @param ns_node the corresponding NS node
/// @param node_map the (total) map from GV nodes to NS nodes
/// @param out_edge_map the (total) map from GV out-edges to NS edges
static void copy_other_node_fields(const node_t *node, ns_node_t *ns_node,
                                   const hashmap_t *node_map,
                                   const hashmap_t *out_edge_map) {
  // TODO: ns_next probably needs no mapping, see assert below.
  node_t *next = ND_next(node);
  if (next != NULL) {
    ns_ND_next(ns_node) = map_node(next, node_map);
    assert(ns_ND_next(ns_node) == ns_node + 1);
  } else {
    ns_ND_next(ns_node) = NULL;
  }
  // TODO: Some of the following may have no uses outside of ns.c and friends,
  // and can be eliminated from that graph and not copied here:
  // ns_in
  copy_elist(node, &ND_in(node), &ns_node->ns_in, out_edge_map);
  // ns_out was done in `copy_graph` step 2
  // ns_tree_in
  // copy_elist(&ND_tree_in(node), &ns_node->ns_tree_in, out_edge_map);
  // ns_tree_out
  // copy_elist(&ND_tree_out(node), &ns_node->ns_tree_out,
  // out_edge_map); ns_par ns_ND_par(ns_node) = translate_edge(ND_par(node),
  // out_edge_map); ns_low, ns_lim, ns_priority
  ns_ND_low(ns_node) = ND_low(node);
  ns_ND_lim(ns_node) = ND_lim(node);
  // ns_ND_priority(ns_node) = ND_priority(node);
}

/// Create an NS graph corresponding to input GV graph, recording mappings.
///
/// Three mappings are recorded: Two hash tables mapping nodes and edges
/// from GraphViz to NS, and a linear array of pointers to GV out edges
/// in edge iteration order, for convenience copying outputs back.
///
/// @param g The input graph
/// @param node_map_ret [out] a pointer to store the node mapping
/// @param edge_map_ret [out] a pointer to store the edge mapping
/// @param source_edges [out] pointer to store a list of source edges
/// @return The new `ns_graph_t`
static ns_graph_t *copy_graph(graph_t *g, hashmap_t **node_map_ret,
                              hashmap_t **edge_map_ret,
                              edge_t ***source_edges) {
  unsigned num_nodes = 0;
  unsigned num_edges = 0;
  for (node_t *n = GD_nlist(g); n; n = ND_next(n)) {
    ++num_nodes;
    num_edges += count_out_edges(n);
  }
  ns_node_t *ns_nodes = gv_calloc(num_nodes, sizeof(ns_node_t));
  ns_edge_t *ns_edges = gv_calloc(num_edges, sizeof(ns_edge_t));
#ifdef DEBUG
  fprintf(stderr, "Allocating sourcee_edges of size %u", num_edges);
#endif // DEBUG
  *source_edges = gv_calloc(num_edges, sizeof(edge_t *));
  // Map from node_t to ns_node_t, to allow translating endpoint nodes of edge_t
  hashmap_t *node_map = hashmap_new_with_allocator(
      gv_alloc, gv_realloc_wrapper, free, sizeof(node_to_ns_node_t),
      3 * num_nodes, // Plan for load-factor of 33%
      0, 0, node_to_ns_node_hash, node_to_ns_node_compare, NULL, NULL);
  // Map from edge_t to ns_edge_t, to facilitate building inedge lists for
  // ns_nodes.

  hashmap_t *out_edge_map = hashmap_new_with_allocator(
      gv_alloc, gv_realloc_wrapper, free, sizeof(edge_to_ns_edge_t),
      3 * num_edges, 0, 0, edge_to_ns_edge_hash, edge_to_ns_edge_compare, NULL,
      NULL);
  // Step 1.
  // Translate nodes, excluding edge and node fields for now.
  // Record the node mapping for use when translating edge and node fields.
  unsigned idx_nodes = 0;
  for (node_t *n = GD_nlist(g); n; n = ND_next(n)) {
    ns_node_t *ns_n = &ns_nodes[idx_nodes];
    copy_node(n, ns_n, node_map);
    ++idx_nodes;
  }

  // Step 2.
  // Translate all edges by enumerating and translating `node` ``out_edge`
  // fields. Record corresponding `out_edge` mappings for convenience later, and
  // also `source_edges` (with `source_edge[i]` corresponding to `ns_edges[i]`
  // for copying out data after NS).
  idx_nodes = 0;
  unsigned idx_edges = 0;
  for (node_t *n = GD_nlist(g); n; n = ND_next(n)) {
    unsigned num_out_edges = count_out_edges(n);
    ns_node_t *ns_node = &ns_nodes[idx_nodes];
    ns_elist *ns_node_out_edges = &ns_ND_out(ns_node);
    ns_alloc_elist(num_out_edges, (*ns_node_out_edges));
    edge_t *e_out;
    for (int i = 0; (e_out = ND_out(n).list[i]); i++) {
      assert(agtail(e_out) == n);
      assert(AGTYPE(e_out) == AGOUTEDGE);
      ns_edge_t *ns_edge = &ns_edges[idx_edges];
#ifdef DEBUG
      fprintf(stderr, "Setting source_edges[%u] = %p\n", idx_edges, e_out);
      fprintf(
          stderr,
          "Noting correspondence of e_out=%p to ns_edge=%p at index %u; edge_t "
          "e_out=%p is out edge #%u of node #%d (node_t n=%p, ns_node=%p)\n",
          e_out, ns_edge, idx_edges, e_out, i, idx_nodes, n, ns_node);
#endif                                    // DEBUG
      (*source_edges)[idx_edges] = e_out; // edge stored is an out edge.
      copy_edge(e_out, ns_edge, node_map, out_edge_map);
      ns_elist_append_in_place(&ns_edges[idx_edges], (*ns_node_out_edges));
      ++idx_edges;
    }
    ++idx_nodes;
  }

  // Step 3.
  // Translate other node fields: `in_edges`, `ns_next`, etc.
  // Now update node_t values FOOBAR in_edges, ns_next,
  idx_nodes = 0;
  for (node_t *n = GD_nlist(g); n; n = ND_next(n)) {
    ns_node_t *ns_node = &ns_nodes[idx_nodes];
    copy_other_node_fields(n, ns_node, node_map, out_edge_map);
    idx_nodes++;
  }

  struct ns_Agraph_s *result = gv_alloc(sizeof(struct ns_Agraph_s));
  result->num_nodes = num_nodes;
  result->num_edges = num_edges;
  result->ns_edges = ns_edges;
  result->ns_nlist = ns_nodes;
  *node_map_ret = node_map;
  *edge_map_ret = out_edge_map;

  // copy TBbalance
  result->tbbalance = alloc_string(agget(g, "TBbalance"));
  result->name = alloc_string(agnameof(g));
  return result;
}

/// Copy NS results back to GV graph from NS graph, and free the NS structures.
///
/// GV graph must be unchanged since NS ns_g was created.
/// The three mappings created by `copy_graph` are used:
/// Two hash tables mapping nodes and edges from GraphViz to NS,
/// and a linear array of pointers to GV edges in NS edge iteration order.
///
/// All inputs except `g` are freed.
///
/// @param ns_g The NS graph returned from @ref copy_graph
/// @param g The original input graph, unchanged since call to @ref copy_graph
/// @param node_map The node_map_ret returned from @ref copy_graph
/// @param out_edge_map The edge_map_ret returned from @ref copy_graph
/// @param source_edges The source_edge returned from @ref copygraph
static void copy_out_and_free(ns_graph_t *ns_g, graph_t *g, hashmap_t *node_map,
                              hashmap_t *out_edge_map, edge_t **source_edges) {
  size_t num_nodes = ns_g->num_nodes;
  size_t num_edges = ns_g->num_edges;
  ns_node_t *ns_nodes = ns_g->ns_nlist;
  ns_edge_t *ns_edges = ns_g->ns_edges;
  size_t idx_nodes = 0;
  for (node_t *n = GD_nlist(g); n; n = ND_next(n)) {
    assert(idx_nodes < num_nodes);
    const ns_node_t *ns_n = &ns_nodes[idx_nodes];
    copy_out_fields_of_node(ns_n, n, node_map, out_edge_map);
    ++idx_nodes;
    if (ns_n->name != NULL) {
      free(ns_n->name);
    }
  }
  assert(idx_nodes == num_nodes);
  unsigned i = 0;
  for (; i < num_edges; ++i) {
    assert(i < num_edges);
    const ns_edge_t *ns_e = &ns_edges[i];
    edge_t *e = source_edges[i]; // note that source edge will be an out_edge
    assert(AGTYPE(e) == AGOUTEDGE);
    copy_out_fields_of_edge(ns_e, e, node_map, out_edge_map);
  }
  assert(i == num_edges);

  free(ns_g->tbbalance);
  free(ns_g->name);
  free(ns_nodes); // note we freed the name fields above.
  free(ns_edges);
  free(ns_g);
  free(source_edges);
  hashmap_free(node_map);
  hashmap_free(out_edge_map);
}

/// Translate @ref ns_graph_t to/from @ref graph_t and call @ref ns_rank2.
///
/// Apply network simplex to rank the nodes in a graph.
///
/// Uses ED_minlen as the internode constraint:
/// • `if a->b with minlen=ml, rank b - rank a >= ml.`
/// Assumes the graph has the following additional structure:
/// • A list of all nodes, starting at GD_nlist, and linked using ND_next.
/// • Out and in edges lists stored in ND_out and ND_in, even if the node
///   doesn't have any out or in edges.
/// The node rank values are stored in ND_rank.
///
/// @param g [in,out] the `graph_t` input and output
/// @param balance Which balancing algorithm to use:
///        * 1 = use @ref TB_balance (reading "Tbbalance" type from graph g)
///        * 2 = use @ref LR_balanace
///        * otherwise uses @ref scan_and_normalize
/// @param maxiter maximum number of times to try to improve NS tree
///                by looking for a better edge
/// @param search_size maximum number of eligible edges to check
///                    each time search is done
/// @return 0 if successful, 1 if graph not connected, 2 if something
///         seriously wrong
int rank2(graph_t *g, int balance, int maxiter, int search_size) {
  hashmap_t *node_map;
  hashmap_t *edge_map;
  edge_t **source_edges;
  ns_graph_t *ns_g = copy_graph(g, &node_map, &edge_map, &source_edges);
  int result = ns_rank2(ns_g, balance, maxiter, search_size);
  copy_out_and_free(ns_g, g, node_map, edge_map, source_edges);
  return result;
}

/// Call @ref rank2 with param `search_size` read from graph
///
/// See @ref rank2 for details
int rank(graph_t *g, int balance, int maxiter) {
  int search_size;
  {
    char *s;
    if ((s = agget(g, "searchsize")))
      search_size = atoi(s);
    else
      search_size = -1; // ns.c will use default if negative.
  }
  return rank2(g, balance, maxiter, search_size);
}
