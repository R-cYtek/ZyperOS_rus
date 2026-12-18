// The Board's MCP endpoint (/board/mcp). OAuth has checked the token before
// a request reaches it: ctx.props holds { personId, client }.
export const mcp = {
  async fetch() {
    return Response.json({ jsonrpc: "2.0", id: null, error: { code: -32601, message: "Not ready yet" } }, { status: 501 });
  },
};
