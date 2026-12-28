// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A handler of a match expression can be a jump statement, or hold one in a
// do-expression. A jump out of the initializer of a variable to a label that is
// in the scope of the variable bypasses the initialization ([stmt.dcl]): it was
// accepted, and the destructor of the variable ran for an object that was never
// constructed. (The same jump out of a do-expression was rejected already.)

struct D {
  D(int);
  ~D();
  int v;
};

int with_goto(int k) {
  D r = match (k) -> int { case 1 => 1; case _ => goto done; }; // expected-error {{cannot jump from this goto statement to its label}} \
                                                                // expected-note {{jump bypasses variable initialization}}
  return r.v;
done:
  return 2;
}

int with_do(int k) {
  D r = match (k) -> int { case int q if (q > 0) => do -> int { goto done; }; case _ => 1; }; // expected-error {{cannot jump from this goto statement to its label}} \
                                                                                             // expected-note {{jump bypasses variable initialization}}
  return r.v;
done:
  return 2;
}

int scalar(int k) {
  int r = match (k) -> int { case 1 => 1; case _ => goto done; }; // expected-error {{cannot jump from this goto statement to its label}} \
                                                                  // expected-note {{jump bypasses variable initialization}}
  return r;
done:
  return 2;
}

int nested(int k) {
  D r(1 + (match (k) -> int { case 1 => 1; case _ => goto done; })); // expected-error {{cannot jump from this goto statement to its label}} \
                                                                     // expected-note {{jump bypasses variable initialization}}
  return r.v;
done:
  return 2;
}

// (Told for the template and for the instantiation, as for a jump over a variable
// that anything else initializes.)
template <class T> int in_template(T k) {
  D r = match (k) -> int { case 1 => 1; case _ => goto done; }; // expected-error 2{{cannot jump from this goto statement to its label}} \
                                                                // expected-note 2{{jump bypasses variable initialization}}
  return r.v;
done:
  return 2;
}
int use = in_template(1); // expected-note {{in instantiation of function template specialization 'in_template<int>' requested here}}

// The jumps that leave the scope of the variable, or that go to a place where it
// is not in scope, bypass nothing.
int out_of_the_block(int k) {
  {
    D r = match (k) -> int { case 1 => 1; case _ => goto done; };
    (void)r;
  }
done:
  return 2;
}

int before_the_variable(int k) {
again:
  D r = match (k) -> int { case 1 => 1; case _ if (--k > 0) => goto again; case _ => 2; };
  return r.v;
}

int loops(int k) {
  while (k-- > 0) {
    D r = match (k) -> int { case 1 => 1; case 2 => break; case _ => continue; };
    (void)r;
  }
  D s = match (k) -> int { case 1 => 1; case _ => return 3; };
  return s.v;
}

int not_an_initializer(int k) {
  int r;
  r = match (k) -> int { case 1 => 1; case _ => goto done; };
  return r;
done:
  return 2;
}
