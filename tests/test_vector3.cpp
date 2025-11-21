#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <paracad/geom/geom.hpp>

using namespace paracad::geom;
using Catch::Matchers::WithinAbs;

TEST_CASE("Vector3 construction", "[vector3]") {
    SECTION("default constructor creates zero vector") {
        Vector3 v;
        CHECK(v.x == 0.0);
        CHECK(v.y == 0.0);
        CHECK(v.z == 0.0);
    }

    SECTION("component constructor") {
        Vector3 v(1.0, 2.0, 3.0);
        CHECK(v.x == 1.0);
        CHECK(v.y == 2.0);
        CHECK(v.z == 3.0);
    }
}

TEST_CASE("Vector3 arithmetic", "[vector3]") {
    Vector3 a(1.0, 2.0, 3.0);
    Vector3 b(4.0, 5.0, 6.0);

    SECTION("addition") {
        Vector3 c = a + b;
        CHECK(c.x == 5.0);
        CHECK(c.y == 7.0);
        CHECK(c.z == 9.0);
    }

    SECTION("subtraction") {
        Vector3 c = b - a;
        CHECK(c.x == 3.0);
        CHECK(c.y == 3.0);
        CHECK(c.z == 3.0);
    }

    SECTION("scalar multiplication") {
        Vector3 c = a * 2.0;
        CHECK(c.x == 2.0);
        CHECK(c.y == 4.0);
        CHECK(c.z == 6.0);

        // Commutative
        Vector3 d = 2.0 * a;
        CHECK(d.x == 2.0);
        CHECK(d.y == 4.0);
        CHECK(d.z == 6.0);
    }

    SECTION("scalar division") {
        Vector3 c = b / 2.0;
        CHECK(c.x == 2.0);
        CHECK(c.y == 2.5);
        CHECK(c.z == 3.0);
    }

    SECTION("negation") {
        Vector3 c = -a;
        CHECK(c.x == -1.0);
        CHECK(c.y == -2.0);
        CHECK(c.z == -3.0);
    }
}

TEST_CASE("Vector3 products", "[vector3]") {
    SECTION("dot product") {
        Vector3 a(1.0, 2.0, 3.0);
        Vector3 b(4.0, 5.0, 6.0);
        // 1*4 + 2*5 + 3*6 = 4 + 10 + 18 = 32
        CHECK(a.dot(b) == 32.0);
    }

    SECTION("cross product") {
        Vector3 x(1.0, 0.0, 0.0);
        Vector3 y(0.0, 1.0, 0.0);
        Vector3 z = x.cross(y);
        CHECK(z.x == 0.0);
        CHECK(z.y == 0.0);
        CHECK(z.z == 1.0);

        // Cross product is anti-commutative
        Vector3 negZ = y.cross(x);
        CHECK(negZ.x == 0.0);
        CHECK(negZ.y == 0.0);
        CHECK(negZ.z == -1.0);
    }
}

TEST_CASE("Vector3 length operations", "[vector3]") {
    SECTION("length of unit vectors") {
        Vector3 x(1.0, 0.0, 0.0);
        CHECK_THAT(x.length(), WithinAbs(1.0, Epsilon));
    }

    SECTION("length of (3, 4, 0)") {
        Vector3 v(3.0, 4.0, 0.0);
        CHECK_THAT(v.length(), WithinAbs(5.0, Epsilon));
    }

    SECTION("lengthSquared") {
        Vector3 v(3.0, 4.0, 0.0);
        CHECK(v.lengthSquared() == 25.0);
    }
}

TEST_CASE("Vector3 normalize", "[vector3]") {
    SECTION("normalizing non-zero vector") {
        Vector3 v(3.0, 4.0, 0.0);
        Vector3 n = v.normalize();
        CHECK_THAT(n.length(), WithinAbs(1.0, Epsilon));
        CHECK_THAT(n.x, WithinAbs(0.6, Epsilon));
        CHECK_THAT(n.y, WithinAbs(0.8, Epsilon));
        CHECK_THAT(n.z, WithinAbs(0.0, Epsilon));
    }

    SECTION("normalizing zero vector returns zero") {
        Vector3 v(0.0, 0.0, 0.0);
        Vector3 n = v.normalize();
        CHECK(n.x == 0.0);
        CHECK(n.y == 0.0);
        CHECK(n.z == 0.0);
    }

    SECTION("normalizing very small vector returns zero") {
        Vector3 v(1e-10, 1e-10, 1e-10);
        Vector3 n = v.normalize();
        CHECK(n.x == 0.0);
        CHECK(n.y == 0.0);
        CHECK(n.z == 0.0);
    }
}

TEST_CASE("Vector3 lerp", "[vector3]") {
    Vector3 a(0.0, 0.0, 0.0);
    Vector3 b(10.0, 20.0, 30.0);

    SECTION("t=0 returns first vector") {
        Vector3 c = a.lerp(b, 0.0);
        CHECK(c.equals(a));
    }

    SECTION("t=1 returns second vector") {
        Vector3 c = a.lerp(b, 1.0);
        CHECK(c.equals(b));
    }

    SECTION("t=0.5 returns midpoint") {
        Vector3 c = a.lerp(b, 0.5);
        CHECK_THAT(c.x, WithinAbs(5.0, Epsilon));
        CHECK_THAT(c.y, WithinAbs(10.0, Epsilon));
        CHECK_THAT(c.z, WithinAbs(15.0, Epsilon));
    }
}

TEST_CASE("Vector3 distance", "[vector3]") {
    Vector3 a(0.0, 0.0, 0.0);
    Vector3 b(3.0, 4.0, 0.0);

    CHECK_THAT(a.distance(b), WithinAbs(5.0, Epsilon));
    CHECK(a.distanceSquared(b) == 25.0);
}

TEST_CASE("Vector3 equals", "[vector3]") {
    SECTION("identical vectors are equal") {
        Vector3 a(1.0, 2.0, 3.0);
        Vector3 b(1.0, 2.0, 3.0);
        CHECK(a.equals(b));
    }

    SECTION("vectors within epsilon are equal") {
        Vector3 a(1.0, 2.0, 3.0);
        Vector3 b(1.0 + Epsilon / 2, 2.0, 3.0);
        CHECK(a.equals(b));
    }

    SECTION("vectors beyond epsilon are not equal") {
        Vector3 a(1.0, 2.0, 3.0);
        Vector3 b(1.0 + Epsilon * 2, 2.0, 3.0);
        CHECK_FALSE(a.equals(b));
    }
}

TEST_CASE("Vector3 GLM conversion", "[vector3]") {
    Vector3 v(1.5, 2.5, 3.5);

    SECTION("to GLM vec3 (float)") {
        glm::vec3 g = v.toGLM();
        CHECK_THAT(static_cast<double>(g.x), WithinAbs(1.5, 1e-6));
        CHECK_THAT(static_cast<double>(g.y), WithinAbs(2.5, 1e-6));
        CHECK_THAT(static_cast<double>(g.z), WithinAbs(3.5, 1e-6));
    }

    SECTION("to GLM dvec3 (double)") {
        glm::dvec3 g = v.toGLMd();
        CHECK(g.x == 1.5);
        CHECK(g.y == 2.5);
        CHECK(g.z == 3.5);
    }

    SECTION("round-trip from GLM") {
        glm::dvec3 g(1.5, 2.5, 3.5);
        Vector3 v2 = Vector3::fromGLM(g);
        CHECK(v2.equals(v));
    }
}
