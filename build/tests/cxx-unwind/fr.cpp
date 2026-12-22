// Frames for the unwind test, compiled twice: V=3 (tables as clang emits them) and V=4 (tables translated to FuncInfo4).
#define C2(a,b) a##b
#define C1(a,b) C2(a,b)
#define F(n) C1(n,V)
typedef void (*fn)(const int *path);
extern "C" void hop(const int *path);          // calls the next step of the path
extern "C" void take(int id), drop(int id), note(int v), leave_by_longjmp(void);
struct Guard { int id; Guard(int i):id(i){ take(i); } ~Guard(){ drop(id); } };       // the "unlock a mutex" destructor
struct Obj { long long pad; int v; Obj(int x); Obj(const Obj &o); ~Obj(); };
extern "C" {
__declspec(noinline) void F(guard)(const int *p){ Guard g(1); hop(p); note(1000); }
__declspec(noinline) void F(guard2)(const int *p){ Guard g(1); { Guard h(2); hop(p); } note(1000); }
__declspec(noinline) void F(catch_int)(const int *p){ Guard g(3); try { Guard h(4); hop(p); note(1000); } catch (int v) { note(v); } note(1); }
__declspec(noinline) void F(catch_all)(const int *p){ Guard g(3); try { Guard h(4); hop(p); note(1000); } catch (...) { note(2); } note(1); }
__declspec(noinline) void F(catch_obj)(const int *p){ try { hop(p); note(1000); } catch (const long &) { note(900); } catch (Obj o) { note(o.v); } note(1); }
__declspec(noinline) void F(catch_miss)(const int *p){ Guard g(3); try { Guard h(4); hop(p); note(1000); } catch (const long &) { note(900); } note(1000); }
__declspec(noinline) void F(rethrow)(const int *p){ Guard g(5); try { Guard h(4); hop(p); note(1000); } catch (...) { Guard k(6); note(3); throw; } }
__declspec(noinline) void F(throw_new)(const int *p){ Guard g(5); try { hop(p); note(1000); } catch (...) { Guard k(6); note(4); throw 77; } }
// a second exception, thrown and caught while the first catch block runs; the inner path follows after a 0
__declspec(noinline) void F(nested)(const int *p){ Guard g(3); try { hop(p); note(1000); } catch (int v) { note(v);
    try { Guard k(6); const int *q=p; while (*q) q++; hop(q+1); note(1000); } catch (int w) { note(w+100); } note(5); } note(1); }
__declspec(noinline) void F(throw_int)(const int *p){ throw 42; }
__declspec(noinline) void F(throw_obj)(const int *p){ throw Obj(43); }
__declspec(noinline) void F(jump)(const int *p){ Guard g(1); leave_by_longjmp(); }
}
