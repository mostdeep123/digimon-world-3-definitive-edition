export interface Env {
  ENVIRONMENT: string;
}

export default {
  async fetch(
    request: Request,
    env: Env
  ): Promise<Response> {
    const url = new URL(request.url);

    if (url.pathname === "/v1/health" && request.method === "GET") {
      return Response.json({
        ok: true,
        service: "dw3-multiplayer",
        environment: env.ENVIRONMENT,
        version: "0.1.0"
      });
    }

    return Response.json(
      {
        ok: false,
        error: "Not Found"
      },
      { status: 404 }
    );
  }
};
