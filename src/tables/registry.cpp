#include "../engine/app.h"

Table *makePoolTable();

Table *makeTable(int id) {
  switch (id) {
    case 1: return makePoolTable();
    default: return nullptr;
  }
}
