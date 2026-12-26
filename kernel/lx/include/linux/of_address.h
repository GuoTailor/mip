#ifndef _LX_LINUX_OF_ADDRESS_H
#define _LX_LINUX_OF_ADDRESS_H

#include <linux/of.h>
#include <linux/ioport.h>

struct device_node *of_find_node_by_type(struct device_node *from, const char *type);
int of_address_to_resource(struct device_node *np, int index, struct resource *r);

#endif
