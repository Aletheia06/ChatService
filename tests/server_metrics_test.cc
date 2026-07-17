#include "server/ServerMetrics.h"

#include <cmath>

namespace
{

bool near(double left, double right)
{
  return std::fabs(left - right) < 0.0001;
}

}  // namespace

int main()
{
  chatservice::ServerMetrics metrics;
  chatservice::MetricsSnapshot empty = metrics.snapshotAndReset(0, 0, 5.0);
  if (empty.onlineUsers != 0 || empty.activeRooms != 0 ||
      empty.intervalMessages != 0 || empty.totalMessages != 0 ||
      empty.totalConnections != 0 || empty.droppedConnections != 0 ||
      !near(empty.messagesPerSecond, 0.0) ||
      !near(empty.averageLatencyMicros, 0.0))
  {
    return 1;
  }

  metrics.recordConnectionOpened();
  metrics.recordConnectionOpened();
  metrics.recordConnectionDropped();
  metrics.recordMessage(-10);
  metrics.recordMessage(100);
  metrics.recordMessage(200);

  chatservice::MetricsSnapshot first = metrics.snapshotAndReset(7, 3, 2.0);
  if (first.onlineUsers != 7 || first.activeRooms != 3 ||
      first.intervalMessages != 3 || first.totalMessages != 3 ||
      first.totalConnections != 2 || first.droppedConnections != 1 ||
      !near(first.messagesPerSecond, 1.5) ||
      !near(first.averageLatencyMicros, 100.0))
  {
    return 2;
  }

  chatservice::MetricsSnapshot reset = metrics.snapshotAndReset(2, 1, 0.0);
  if (reset.onlineUsers != 2 || reset.activeRooms != 1 ||
      reset.intervalMessages != 0 || reset.totalMessages != 3 ||
      reset.totalConnections != 2 || reset.droppedConnections != 1 ||
      !near(reset.messagesPerSecond, 0.0) ||
      !near(reset.averageLatencyMicros, 0.0))
  {
    return 3;
  }
  return 0;
}
