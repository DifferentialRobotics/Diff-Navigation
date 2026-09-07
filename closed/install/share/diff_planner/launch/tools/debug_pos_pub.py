import rospy
from nav_msgs.msg import Odometry
from geometry_msgs.msg import Pose, Point, Quaternion
import sys

def create_odom_msg(position):
    # 创建一个Odometry消息
    odom_msg = Odometry()

    # 设置消息头
    odom_msg.header.stamp = rospy.Time.now()
    odom_msg.header.frame_id = "world"

    # 设置位置
    odom_msg.pose.pose.position = Point(*position)

    # 设置默认的方向（四元数）
    odom_msg.pose.pose.orientation = Quaternion(0, 0, 0, 1)

    return odom_msg

def parse_position(input_str):
    # 将输入字符串解析为位置列表
    position = list(map(float, input_str.split()))
    return position

if __name__ == "__main__":
    # 初始化ROS节点
    rospy.init_node('odom_publisher')

    # 创建一个发布者
    odom_pub = rospy.Publisher('/debug_pos_pub', Odometry, queue_size=10)

    # 从命令行参数读取输入字符串
    if len(sys.argv) == 2:
        input_str = sys.argv[1]

        # 处理逗号或分号分割的字符串
        input_str = input_str.replace(',', ' ').replace(';', ' ')
        position = parse_position(input_str)
    elif len(sys.argv) == 4:
        # 处理三个单独的参数
        position = list(map(float, sys.argv[1:]))

    print("Position:", position)
    # 创建Odometry消息
    odom_msg = create_odom_msg(position)

    # 发布消息
    rate = rospy.Rate(1)  # 1 Hz
    while not rospy.is_shutdown():
        odom_pub.publish(odom_msg)
        rate.sleep()