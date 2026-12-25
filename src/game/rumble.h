#pragma once
struct X86Context;

void GunRumbleLook(X86Context& ctx);  // game thread, ctx.ecx = the player whose look is about to run
